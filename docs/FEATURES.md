# Feature checklist

Every planned feature, grouped by area. Build order is in [ROADMAP.md](../ROADMAP.md).

**Priority**

- **A:** needed for the phase to count as finished
- **B:** planned, and can slip without blocking the phase
- **C:** stretch or research, and may be dropped

**Phase** is when it gets built. ✅ works and has a passing test. 🟡 partly there, or built but untested. ☐ not built.

| # | Area | Code | A | B | C | Total |
|---|---|---|---|---|---|---|
| 1 | Sessions and files | `SES` | 15 | 9 | 0 | 24 |
| 2 | Transport and navigation | `TRN` | 13 | 7 | 0 | 20 |
| 3 | Tracks | `TRK` | 16 | 3 | 0 | 19 |
| 4 | Editing | `EDT` | 31 | 9 | 0 | 40 |
| 5 | Recording | `REC` | 12 | 6 | 1 | 19 |
| 6 | Mixing and routing | `MIX` | 14 | 6 | 0 | 20 |
| 7 | Automation | `AUT` | 7 | 6 | 1 | 14 |
| 8 | Video | `VID` | 16 | 9 | 0 | 25 |
| 9 | Built-in effects | `FX` | 20 | 19 | 0 | 39 |
| 10 | MIDI and composition | `MID` | 11 | 9 | 1 | 21 |
| 11 | Instruments | `INS` | 4 | 5 | 1 | 10 |
| 12 | Post-production | `PST` | 12 | 8 | 4 | 24 |
| 13 | Time, pitch and restoration | `TPR` | 7 | 6 | 1 | 14 |
| 14 | Export and exchange | `EXP` | 9 | 7 | 1 | 17 |
| 15 | Plugins, control and scripting | `PLG` | 3 | 4 | 2 | 9 |
| 16 | Game audio | `GAM` | 4 | 5 | 0 | 9 |
| 17 | Collaboration (optional) | `COL` | 0 | 4 | 2 | 6 |
| 18 | Interface and settings | `UIX` | 12 | 2 | 0 | 14 |
| | **Total** | | **206** | **124** | **14** | **344** |

## 1. Sessions and files

### Sessions

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | SES-01 | New session | Name, sample rate, bit depth, frame rate, start timecode, location | 1 | A |
| ✅ | SES-02 | Sample rates | 44.1, 48, 88.2 and 96 kHz | 1 | A |
| ☐ | SES-03 | High sample rates | 176.4 and 192 kHz where the device allows | 1 | B |
| ✅ | SES-04 | Bit depths | 16-bit, 24-bit and 32-bit float files | 1 | A |
| ✅ | SES-05 | Save, Save As, Save Copy In | Copy can include or exclude audio | 1 | A |
| ✅ | SES-06 | Autosave and crash recovery | Continuous edit log plus timed backups | 1 | A |
| ✅ | SES-07 | Reopen recent | List with last-opened date | 1 | A |
| ✅ | SES-08 | Session templates | Music, post, podcast, sound design, blank | 1 | B |
| ✅ | SES-09 | Archive and restore | Single file with all media | 7 | A |
| ✅ | SES-10 | Import session data | Bring chosen tracks, routing or plugins from another session | 7 | B |
| ✅ | SES-11 | Revert to backup | Browse saves by time | 1 | B |
| ✅ | SES-12 | Session notes | Free text and per-track comments | 1 | B |

### Media

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | SES-13 | Import audio | WAV, AIFF, FLAC, MP3, AAC, Ogg | 1 | A |
| 🟡 | SES-14 | Drag and drop | To the timeline, a track, or the clip list <br>_Dropping files on the timeline and tracks works. Dragging from the clip list is untested_ | 1 | A |
| ✅ | SES-15 | Sample rate conversion | High quality, on import | 1 | A |
| ✅ | SES-16 | Broadcast WAV timestamps | Read and write the original position | 1 | A |
| 🟡 | SES-17 | iXML and field recorder metadata | Scene, take, channel names <br>_Scene and take are read. Channel names are not used_ | 7 | B |
| ✅ | SES-18 | Clip list | Search, sort, rename, find on timeline | 1 | A |
| ✅ | SES-19 | Media browser | Preview folders in time with the session, tags, favourites | 3 | B |
| ✅ | SES-20 | Batch rename | Find, replace, number, prefix | 3 | B |
| ✅ | SES-21 | Relink missing files | Search by name, length and content | 1 | A |
| ✅ | SES-22 | Remove unused | Lists what goes before deleting | 3 | B |
| ✅ | SES-23 | Storage meter | Space used and left, with warnings | 1 | A |
| ✅ | SES-24 | Save to real folder | Chrome and Edge | 1 | A |

## 2. Transport and navigation

### Transport

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | TRN-01 | Play, stop, return to zero | Spacebar control | 1 | A |
| ✅ | TRN-02 | Fast forward and rewind | Buttons and keys | 1 | A |
| ✅ | TRN-03 | Loop playback | Seamless at any length | 1 | A |
| ✅ | TRN-04 | Pre-roll and post-roll | Set by time or bars | 1 | A |
| ✅ | TRN-05 | Insertion follows playback | On or off | 3 | A |
| ✅ | TRN-06 | Dynamic transport | Play range separate from edit selection | 3 | B |
| ✅ | TRN-07 | Half-speed and variable-speed playback | Forward and reverse shuttle | 3 | B |
| ✅ | TRN-08 | Numeric keypad transport | Pro Tools-style | 1 | B |

### Counters, rulers and locations

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | TRN-09 | Main and sub counters | Bars and beats, min:sec, timecode, samples, feet and frames | 1 | A |
| ✅ | TRN-10 | Rulers | Show or hide each time format | 1 | A |
| ✅ | TRN-11 | Type to locate | Enter a position in any format | 1 | A |
| ✅ | TRN-12 | Markers | Named, coloured, numbered | 3 | A |
| ✅ | TRN-13 | Memory locations | Store selection, zoom, track visibility and groups | 3 | A |
| ✅ | TRN-14 | Track markers | Markers belonging to one track | 3 | B |
| ✅ | TRN-15 | Marker lists | Import and export as text | 3 | B |
| ✅ | TRN-16 | Zoom | Horizontal, vertical, waveform, to selection, to fit | 1 | A |
| ✅ | TRN-17 | Zoom presets and toggle | Five slots and a toggle | 3 | A |
| ✅ | TRN-18 | Scrolling modes | None, page, continuous | 1 | A |
| ✅ | TRN-19 | Universe view | Whole-session overview | 3 | B |
| ✅ | TRN-20 | Track pin | Keep chosen tracks at the top of the window | 3 | B |

## 3. Tracks

### Types

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | TRK-01 | Audio track | Mono and stereo, multichannel in Phase 9 | 1 | A |
| ✅ | TRK-02 | Aux input | Effects returns and submixes | 4 | A |
| ✅ | TRK-03 | Master fader | Controls an output or bus | 4 | A |
| ✅ | TRK-04 | VCA master | Controls a group without passing audio | 4 | A |
| ✅ | TRK-05 | Basic and routing folders | Nested | 4 | B |
| 🟡 | TRK-06 | MIDI track | Sends to an instrument or device <br>_Drives instrument tracks. Sending to hardware is untested_ | 8 | A |
| ✅ | TRK-07 | Instrument track | MIDI and audio in one | 8 | A |
| ✅ | TRK-08 | Video track | See section VID | 2 | A |

### Management

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | TRK-09 | Create, duplicate, delete, reorder | Including several at once | 1 | A |
| ✅ | TRK-10 | Name and colour | Palette plus custom | 1 | A |
| ✅ | TRK-11 | Mute and solo | Solo in place, solo safe, exclusive solo | 1 | A |
| ☐ | TRK-12 | Listen modes | After-fader and pre-fader listen | 4 | B |
| ✅ | TRK-13 | Track height | Micro to fit-to-window | 1 | A |
| ✅ | TRK-14 | Show and hide | Track list with search and filters | 3 | A |
| ✅ | TRK-15 | Make inactive | Frees processing and keeps settings | 4 | A |
| ✅ | TRK-16 | Freeze | Temporary render | 4 | A |
| ✅ | TRK-17 | Commit | Permanent render to a new track | 4 | A |
| ✅ | TRK-18 | Track presets | Save the whole channel | 4 | B |
| ✅ | TRK-19 | Sample or tick timebase | Per track | 1 | A |

## 4. Editing

### Modes and tools

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | EDT-01 | Slip mode | Free movement | 3 | A |
| ✅ | EDT-02 | Grid mode | Absolute and relative | 3 | A |
| ✅ | EDT-03 | Shuffle mode | Clips close up and push along | 3 | A |
| ✅ | EDT-04 | Spot mode | Place by typed position or original timestamp | 3 | A |
| ✅ | EDT-05 | Zoomer tool | Click and drag | 3 | A |
| ✅ | EDT-06 | Trim tool | Standard, time stretch and loop | 3 | A |
| ✅ | EDT-07 | Selector tool | With linked track selection | 3 | A |
| ✅ | EDT-08 | Grabber tool | Time, separation and object | 3 | A |
| ✅ | EDT-09 | Smart Tool | Trim, select, grab and fade by cursor position | 3 | A |
| ✅ | EDT-10 | Pencil tool | Draw automation and repair waveforms | 3 | B |
| ✅ | EDT-11 | Scrub tool | Audible scrub with picture | 3 | B |

### Clip editing

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | EDT-12 | Cut, copy, paste, duplicate, repeat | Including special paste for automation | 3 | A |
| ✅ | EDT-13 | Separate and heal | At selection, grid or transients | 3 | A |
| ✅ | EDT-14 | Trim to selection or insertion | Start and end | 3 | A |
| ✅ | EDT-15 | Nudge | Set value in any time format | 3 | A |
| ✅ | EDT-16 | Slip contents | Move audio inside a fixed clip | 3 | A |
| ✅ | EDT-17 | Sync points | Align by a point inside the clip | 3 | A |
| ✅ | EDT-18 | Snap to start, sync point or end | Relative to playhead or another clip | 3 | A |
| ✅ | EDT-19 | Mute and lock clips | Edit lock and time lock | 3 | A |
| ✅ | EDT-20 | Clip groups | Nested, with ungroup and regroup | 3 | A |
| ✅ | EDT-21 | Clip looping | Trim to any repeat count | 3 | A |
| ✅ | EDT-22 | Consolidate | Render to one file | 3 | A |
| ✅ | EDT-23 | Reverse, invert, normalise, DC removal | Rendered, original kept | 3 | B |
| ✅ | EDT-24 | Tab to Transient | Forward, back and select between | 3 | A |
| ✅ | EDT-25 | Strip Silence | Threshold, padding and preview | 3 | A |
| ✅ | EDT-26 | Insert silence and cut time | All tracks, including tempo and markers | 3 | B |
| ✅ | EDT-27 | Edit and mix groups | Shared or separate, quick suspend | 3 | A |
| ✅ | EDT-28 | Undo history | Named list, jump to any step | 3 | A |
| 🟡 | EDT-29 | Replace clip | Swap all matching clips <br>_Replaces clips. Untested on every matching clip at once_ | 3 | B |
| ☐ | EDT-30 | Clip effects | Gain, EQ and dynamics saved on the clip | 3 | B |

### Fades and gain

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | EDT-31 | Fade in, out and crossfade | Equal power, equal gain, S-curve, custom | 3 | A |
| ✅ | EDT-32 | Batch fades | Across many clips | 3 | A |
| ✅ | EDT-33 | Automatic edge fades | Click prevention | 3 | A |
| ✅ | EDT-34 | Clip gain | Static and line, follows the clip | 3 | A |
| ✅ | EDT-35 | Convert clip gain and volume automation | Both directions | 3 | B |

### Playlists and comping

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | EDT-36 | Alternate playlists | Unlimited per track | 3 | A |
| ✅ | EDT-37 | Playlist view | Audition and promote by selection | 3 | A |
| ✅ | EDT-38 | Take ratings | Filter by rating | 3 | A |
| ✅ | EDT-39 | Quick swipe comping | Drag across takes with automatic crossfades | 3 | B |
| ☐ | EDT-40 | Target playlists | Send chosen parts to a named comp | 3 | B |

## 5. Recording

### Input

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | REC-01 | Device and channel selection | Per track | 5 | A |
| ✅ | REC-02 | Input capability check | Shows real channel count, rate and processing state | 5 | A |
| ✅ | REC-03 | Record arm and input monitoring | Auto and input-only | 5 | A |
| ✅ | REC-04 | Voice processing off | Requested and verified | 5 | A |
| ✅ | REC-05 | Input meters and clip hold | Before recording starts | 5 | A |
| ✅ | REC-06 | Latency calibration | Loopback measurement per device | 5 | A |
| ✅ | REC-07 | Manual record offset | In samples or ms | 5 | B |
| 🟡 | REC-08 | More than two inputs | If the browser and device expose them <br>_Up to 8 channels are coded. Never tried on a real interface_ | 5 | C |

### Modes

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | REC-09 | Standard record | New file per pass | 5 | A |
| ✅ | REC-10 | Punch in and out | By selection, with pre-roll | 5 | A |
| ✅ | REC-11 | QuickPunch | Punch on the fly during playback | 5 | A |
| ✅ | REC-12 | Loop record | Each pass becomes a take | 5 | A |
| ✅ | REC-13 | TrackPunch | Arm and punch individual tracks | 5 | B |
| ✅ | REC-14 | Destructive record | Explicit opt-in with a warning | 5 | B |
| 🟡 | REC-15 | Click and count-in | Own sounds and routing <br>_Click and count-in work. No choice of click sound or routing_ | 5 | A |
| ✅ | REC-16 | Disk-safe recording | At most one second lost in a crash | 5 | A |
| 🟡 | REC-17 | Retrospective record | Capture recent MIDI already played. Audio while armed <br>_MIDI only, not audio_ | 5 | B |
| ✅ | REC-18 | Bus recording | Print any bus to a track | 5 | B |
| ☐ | REC-19 | Talkback and listenback | With dim | 5 | B |

## 6. Mixing and routing

### Mix window

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | MIX-01 | Channel strips | Narrow and wide | 4 | A |
| ✅ | MIX-02 | Volume fader | -inf to +12 dB, fine adjust, type a value | 1 | A |
| 🟡 | MIX-03 | Pan | Stereo dual pan, selectable pan law <br>_Dual pan works. One pan law (-3 dB), no choice_ | 1 | A |
| ✅ | MIX-04 | Ten inserts per track | Drag to move, copy or reorder | 4 | A |
| ✅ | MIX-05 | Ten sends per track | Pre or post fader, with pan and mute | 4 | A |
| ✅ | MIX-06 | Sends on faders | Mix a cue across all tracks | 4 | A |
| ✅ | MIX-07 | Meters | Peak, RMS, VU, K-scales, with hold and clip | 1 | A |
| ✅ | MIX-08 | Gain reduction meters | On each channel | 4 | B |
| ✅ | MIX-09 | Mixer snapshots | Store and compare | 4 | B |
| ✅ | MIX-10 | Copy channel settings | All or chosen parts | 4 | A |
| ✅ | MIX-11 | Spill | Show only the members of a VCA or folder | 4 | B |

### Routing

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | MIX-12 | Buses | Internal and output, named | 4 | A |
| 🟡 | MIX-13 | I/O setup | Inputs, outputs and buses, with saved layouts <br>_Buses are named and saved. One stereo hardware output_ | 4 | A |
| ✅ | MIX-14 | Sidechain | From any bus or track | 4 | A |
| ☐ | MIX-15 | Multiple outputs per track | Main plus extra destinations | 4 | A |
| ✅ | MIX-16 | Automatic delay compensation | All paths, with a readout per track | 4 | A |
| ☐ | MIX-17 | Manual delay adjustment | Per track | 4 | B |
| ✅ | MIX-18 | Feedback detection | Prevents and explains loops | 4 | A |
| 🟡 | MIX-19 | Control room | Monitor level, dim, mono, mute, alternate speakers <br>_Level, dim, mono and mute work. Speaker switching is untested_ | 4 | B |
| ☐ | MIX-20 | Cue mixes | Separate headphone balances where outputs allow | 4 | B |

## 7. Automation

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | AUT-01 | Automate everything | Volume, pan, mute, sends and plugin parameters | 4 | A |
| ✅ | AUT-02 | Off, Read, Touch, Latch, Write | Per track | 4 | A |
| ✅ | AUT-03 | Touch/Latch and Trim modes | Trim offsets existing moves | 4 | B |
| ✅ | AUT-04 | Automation lanes | Several visible per track | 4 | A |
| ✅ | AUT-05 | Breakpoint editing | Add, drag, thin, cut, copy, paste | 4 | A |
| ✅ | AUT-06 | Curves | Linear, exponential, S-curve and steps | 4 | A |
| ✅ | AUT-07 | Drawing shapes | Free, line, triangle, square, random | 4 | A |
| ✅ | AUT-08 | Follows edits | Moves with clips, or stays put | 4 | A |
| ✅ | AUT-09 | Write to start, end, all or selection | Manual write commands | 4 | B |
| 🟡 | AUT-10 | Preview and capture | Try a setting before writing <br>_Capture is tested. Preview is built but untested_ | 4 | B |
| 🟡 | AUT-11 | AutoMatch time | Glide back to earlier values <br>_Built, untested_ | 4 | B |
| ✅ | AUT-12 | Suspend by type | Whole session or one track | 4 | B |
| ✅ | AUT-13 | Thinning | Adjustable amount | 4 | B |
| ☐ | AUT-14 | Automation modulators | LFO and envelope follower | 4 | C |

## 8. Video

The essential requirement. Core items arrive in Phase 2, before editing and mixing are finished.

### Playback

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | VID-01 | Import video | MP4, MOV and WebM | 2 | A |
| ✅ | VID-02 | Codec check on import | Says plainly what will and won't play | 2 | A |
| ✅ | VID-03 | Frame-accurate playback | Locked to the audio clock | 2 | A |
| ✅ | VID-04 | Frame-accurate scrub and jog | Single-frame steps | 2 | A |
| ✅ | VID-05 | Play during loop, record and edit | No audio interruption | 2 | A |
| ✅ | VID-06 | Quality setting | Full, half, quarter. Frames drop before audio | 2 | A |
| ✅ | VID-07 | Sync offset | Frames or ms, saved per display | 2 | A |
| ✅ | VID-08 | Proxy files | Lighter version for heavy sources | 2 | B |
| ✅ | VID-09 | ProRes | Add-on decoder | 2 | B |

### Window and timeline

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | VID-10 | Video window | Dock, float, resize, fit | 2 | A |
| 🟡 | VID-11 | Second monitor and full screen | Remembers its place <br>_Second window works. Full screen is untested_ | 2 | A |
| ✅ | VID-12 | Video track with thumbnails | Frame or block view | 2 | A |
| ✅ | VID-13 | Extract audio from video | All tracks, in sync | 2 | A |
| ✅ | VID-14 | Move, trim and spot video | To a timecode or frame | 2 | A |
| ✅ | VID-15 | Several clips and video tracks | Switch between cuts | 2 | B |
| ✅ | VID-16 | Timecode rates | 23.976, 24, 25, 29.97 and 30 with drop-frame, 50, 59.94, 60 | 2 | A |
| ✅ | VID-17 | Timecode ruler and session start | Offset, usually 01:00:00:00 | 2 | A |
| ✅ | VID-18 | Timecode overlay | Position, size and opacity | 2 | A |
| ✅ | VID-19 | Feet and frames | 35 mm | 2 | B |
| ✅ | VID-20 | Frame rate mismatch warning | With pull-up and pull-down options | 2 | B |
| ✅ | VID-21 | Scene cut detection | Markers at picture cuts | 9 | B |
| ✅ | VID-22 | Compare two cuts | Side by side or wipe | 9 | B |

### Export

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | VID-23 | Export video with new mix | Copies the picture untouched when possible | 7 | A |
| ✅ | VID-24 | Re-encode with overlays | H.264, burnt-in timecode | 7 | B |
| ✅ | VID-25 | Multiple audio tracks | Where the container allows | 7 | B |

## 9. Built-in effects

Each has bypass, presets, A/B, undo, sidechain where useful, and full automation.

### Dynamics

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | FX-01 | Compressor | Peak or RMS, knee, lookahead, mix, sidechain filter | 6 | A |
| ✅ | FX-02 | Limiter | True peak, lookahead | 6 | A |
| ✅ | FX-03 | Gate and expander | Hold, range, hysteresis | 6 | A |
| ✅ | FX-04 | De-esser | Wideband and split | 6 | A |
| ✅ | FX-05 | Multiband compressor | Four bands | 6 | B |
| ✅ | FX-06 | Bus compressor | Stepped controls, own design | 6 | B |
| ✅ | FX-07 | Transient shaper | Attack and sustain | 6 | B |
| ✅ | FX-08 | Dynamic EQ | Per-band threshold | 6 | B |

### EQ and filters

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | FX-09 | Parametric EQ | Eight bands with live spectrum | 6 | A |
| ✅ | FX-10 | High and low-pass filters | 6 to 48 dB per octave | 6 | A |
| ✅ | FX-11 | Linear phase EQ | Latency reported | 6 | B |
| ✅ | FX-12 | Creative filter | Envelope and LFO | 6 | B |
| ✅ | FX-13 | EQ match | From a reference | 6 | B |
| ✅ | FX-14 | Telephone, radio and speaker effects | Worldising for post | 6 | A |

### Space and time

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | FX-15 | Algorithmic reverb | Room, hall, plate, chamber | 6 | A |
| ✅ | FX-16 | Convolution reverb | Load your own impulse responses | 6 | A |
| ✅ | FX-17 | Delay | Sync, ping-pong, filter, feedback | 6 | A |
| ✅ | FX-18 | Tape and multi-tap delay | Modulation and saturation | 6 | B |
| ✅ | FX-19 | Shimmer and freeze | Ambient and drone design | 6 | B |
| ✅ | FX-20 | Impulse response maker | From a recorded sweep | 6 | B |

### Colour, modulation and pitch

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | FX-21 | Saturation and distortion | Several curves, oversampled | 6 | A |
| ✅ | FX-22 | Bitcrusher | Bit depth and rate | 6 | B |
| ✅ | FX-23 | Chorus, flanger, phaser | Tempo sync | 6 | A |
| ✅ | FX-24 | Tremolo, auto-pan, ring mod, frequency shifter | Audio-rate where useful | 6 | B |
| ✅ | FX-25 | Pitch shifter | With formant control | 6 | A |
| ✅ | FX-26 | Vocoder | Internal or external carrier | 6 | B |
| ✅ | FX-27 | Granular processor | Texture design | 6 | B |
| 🟡 | FX-28 | Doppler | Pass-by with path editor <br>_Works with speed and distance controls. No path editor_ | 6 | B |

### Utility and metering

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | FX-29 | Trim | Gain, polarity, channel swap, mono | 6 | A |
| ✅ | FX-30 | Stereo width and mid/side | With mono bass option | 6 | A |
| ✅ | FX-31 | Signal generator | Sine, sweep, noise, pips | 6 | A |
| ✅ | FX-32 | Loudness meter | Integrated, short-term, momentary, range, true peak | 6 | A |
| ✅ | FX-33 | Spectrum and spectrogram | Adjustable resolution | 6 | A |
| ✅ | FX-34 | Phase and correlation | With goniometer | 6 | A |
| ✅ | FX-35 | Tuner | Guitar and vocal | 6 | B |
| ✅ | FX-36 | Reference player | Level-matched comparison | 6 | B |

### Rendered processing

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | FX-37 | Apply any effect to a clip | Preview, handles, whole file or selection | 6 | A |
| ✅ | FX-38 | Processing chains | Several effects at once | 6 | B |
| ✅ | FX-39 | Batch process | Many clips together | 6 | B |

## 10. MIDI and composition

### Editing

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | MID-01 | Piano roll | Draw, move, trim, velocity, multi-track view | 8 | A |
| ✅ | MID-02 | Controller lanes | CC, pitch bend, aftertouch | 8 | A |
| ✅ | MID-03 | Quantise | Grid, strength, swing, tuplets, groove | 8 | A |
| 🟡 | MID-04 | Input quantise | While recording <br>_Built, untested_ | 8 | B |
| ✅ | MID-05 | Transpose, velocity and duration tools | With scale lock | 8 | A |
| ✅ | MID-06 | Drum editor and step sequencer | Per-step probability and ratchet | 8 | A |
| ✅ | MID-07 | Event list | Exact values | 8 | B |
| ☐ | MID-08 | Notation view | View and print | 8 | C |
| ✅ | MID-09 | Merge, replace and loop recording | MIDI | 8 | A |
| ✅ | MID-10 | MIDI effects | Arpeggiator, chords, scale, humanise, note repeat | 8 | B |
| ☐ | MID-11 | MPE | Per-note expression | 8 | B |

### Input and sync

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | MID-12 | MIDI devices | Where the browser supports Web MIDI | 8 | A |
| ✅ | MID-13 | Computer keyboard as piano | With octave and velocity | 8 | A |
| ✅ | MID-14 | MIDI learn | Any parameter | 8 | A |
| 🟡 | MID-15 | MIDI clock and MTC | Send. Receiving is experimental <br>_Sends clock and MTC. Untested with hardware_ | 8 | B |
| 🟡 | MID-16 | MIDI timing offset | Per device <br>_Built, untested_ | 8 | B |

### Tempo and structure

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | MID-17 | Tempo map | Steps, ramps, tap tempo | 8 | A |
| ✅ | MID-18 | Metre map | Any time signature | 8 | A |
| ✅ | MID-19 | Identify beat | Build tempo from a recording | 8 | B |
| ✅ | MID-20 | Key and chord tracks | Guide editing and MIDI effects | 8 | B |
| ✅ | MID-21 | Arranger track | Reorder song sections | 8 | B |

## 11. Instruments

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | INS-01 | Subtractive synth | Oscillators, filters, envelopes, LFOs, mod matrix | 8 | A |
| ✅ | INS-02 | Sampler | Zones, velocity layers, loops, slicing | 8 | A |
| 🟡 | INS-03 | Drum machine | Pads, choke groups, per-pad outputs <br>_No separate output per pad_ | 8 | A |
| ✅ | INS-04 | FM synth | Six operators | 8 | B |
| ✅ | INS-05 | Wavetable synth | Import your own tables | 8 | B |
| ✅ | INS-06 | Granular synth | From any clip | 8 | B |
| ✅ | INS-07 | Electric piano and organ | Modelled | 8 | B |
| ✅ | INS-08 | SFZ import | Common features first | 8 | C |
| 🟡 | INS-09 | Preset browser | Tags, favourites, search <br>_Menu of presets. No tags or search_ | 8 | A |
| ☐ | INS-10 | Clip launcher | Loop-based sketching | 8 | B |

## 12. Post-production

### Dialogue and ADR

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | PST-01 | ADR cue list | Character, line, in and out, status, notes | 9 | A |
| ✅ | PST-02 | Streamers, beeps and countdown | Drawn over picture | 9 | A |
| ✅ | PST-03 | ADR record modes | Rehearse, record, play back, with muted production sound | 9 | A |
| ✅ | PST-04 | Take management | Ratings and best take | 9 | A |
| 🟡 | PST-05 | Cue sheet import and export | CSV and PDF <br>_CSV both ways. PDF through the print dialog_ | 9 | B |
| ✅ | PST-06 | Room tone fill | Build a longer bed from a selection | 9 | B |
| ✅ | PST-07 | Dialogue alignment | Match ADR timing to the original | 9 | C |
| ☐ | PST-08 | Transcription | Searchable, on-device if practical | 9 | C |

### Foley and sound editing

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | PST-09 | Foley cue list | Feet, moves and props by character | 9 | A |
| ✅ | PST-10 | Spotting list | Notes tied to timecode | 9 | A |
| ✅ | PST-11 | Field recorder workflow | Find matching channels by timecode | 9 | B |
| ✅ | PST-12 | Sound library search | Local metadata search and spot to timeline | 9 | B |
| 🟡 | PST-13 | Conform | Move edits to match a new cut using EDL or AAF <br>_EDL cuts only. No AAF or dissolves_ | 9 | B |
| ☐ | PST-14 | Change list from two videos | Suggested matches to approve | 9 | C |

### Surround and delivery

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ☐ | PST-15 | Surround formats | LCR, quad, 5.1, 7.1 | 9 | A |
| ☐ | PST-16 | Immersive bed | 5.1.4 and 7.1.4 | 9 | B |
| ☐ | PST-17 | Surround panner | Divergence, LFE, automation | 9 | A |
| ☐ | PST-18 | Downmix and fold-down | Editable coefficients | 9 | A |
| ☐ | PST-19 | Binaural monitoring | Generic head model, for monitoring only | 9 | B |
| ☐ | PST-20 | Ambisonics | First to third order, for VR and games | 9 | B |
| ✅ | PST-21 | Loudness targets | Editable EBU R128, ATSC A/85 and streaming presets | 9 | A |
| ✅ | PST-22 | Loudness report | Pass or fail with timecode of problems | 9 | A |
| ✅ | PST-23 | Stem setup | Dialogue, music, effects and M&E | 9 | A |
| ☐ | PST-24 | ADM BWF export | Research item. No claim of Dolby approval | 9 | C |

## 13. Time, pitch and restoration

### Time and pitch

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | TPR-01 | Time stretch | Rhythmic, polyphonic, solo, varispeed | 10 | A |
| ✅ | TPR-02 | Elastic audio | Warp markers and tempo following | 10 | A |
| ✅ | TPR-03 | Quantise audio | One track or phase-locked groups | 10 | A |
| ✅ | TPR-04 | Slice to clips or sampler | From transients | 10 | B |
| ✅ | TPR-05 | Vocal pitch editor | Notes, drift, vibrato, formant | 10 | A |
| ✅ | TPR-06 | Automatic pitch correction | Key, speed, humanise | 10 | B |
| ✅ | TPR-07 | Groove extraction | From audio or MIDI | 10 | B |
| ✅ | TPR-08 | Key and tempo detection | With confidence shown | 10 | B |

### Restoration

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | TPR-09 | Broadband noise reduction | Learned profile and adaptive | 10 | A |
| ✅ | TPR-10 | Hum removal | 50 and 60 Hz with harmonics | 10 | A |
| ✅ | TPR-11 | De-click and de-clip | With preview of what is removed | 10 | A |
| ✅ | TPR-12 | De-reverb | Speech first | 10 | B |
| ✅ | TPR-13 | Spectral editor | Paint, attenuate, repair | 10 | B |
| ☐ | TPR-14 | Stem separation | Only with a suitably licensed model that runs locally | 10 | C |

## 14. Export and exchange

### Bounce

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | EXP-01 | Bounce mix | Offline or real time, selection or session | 7 | A |
| ✅ | EXP-02 | Formats | WAV, AIFF, FLAC, MP3, AAC and Opus | 7 | A |
| ✅ | EXP-03 | Several formats at once | From one pass | 7 | A |
| ✅ | EXP-04 | Stems and buses | With or without master processing | 7 | A |
| ✅ | EXP-05 | Track bounce | Aligned to session start or timestamp | 7 | A |
| ✅ | EXP-06 | Dither | TPDF and noise-shaped | 7 | A |
| ✅ | EXP-07 | Loudness and peak normalising | With a report | 7 | A |
| ✅ | EXP-08 | Tails and handles | Automatic tail detection | 7 | A |
| ✅ | EXP-09 | Metadata and artwork | Tags, ISRC, broadcast data | 7 | B |
| ✅ | EXP-10 | Naming rules | Track, date, version, number | 7 | B |
| ✅ | EXP-11 | Bounce queue | Runs while you keep working | 7 | B |

### Exchange

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ☐ | EXP-12 | AAF import | Clips, fades, gain, handles, with a report of anything skipped | 7 | B |
| ☐ | EXP-13 | AAF export | Embedded or linked media | 7 | B |
| ✅ | EXP-14 | EDL import | For conform | 7 | B |
| ✅ | EXP-15 | MIDI file import and export | With tempo and markers | 8 | A |
| ✅ | EXP-16 | DAWproject | Open exchange format used by several DAWs | 7 | C |
| ✅ | EXP-17 | Session report as text | Tracks, clips, plugins, timecode | 7 | B |

## 15. Plugins, control and scripting

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | PLG-01 | Web Audio Modules host | Load, automate, save, compensate | 11 | A |
| ✅ | PLG-02 | Plugin manager | Approve, disable, search, favourites | 11 | A |
| ✅ | PLG-03 | Safe mode | Open a session with plugins off | 11 | A |
| ✅ | PLG-04 | Effect scripting | Write an effect in a code panel | 11 | B |
| ✅ | PLG-05 | Batch scripting | Run commands across a session | 11 | B |
| ✅ | PLG-06 | Macros | Record a chain of commands to one key | 11 | B |
| ✅ | PLG-07 | Mackie Control | Faders, transport, meters, banks | 11 | B |
| ☐ | PLG-08 | Remote control page | Phone or tablet on the same network | 11 | C |
| ☐ | PLG-09 | Native helper app | Possible route to better latency and real plugins. Separate project | 11 | C |

## 16. Game audio

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | GAM-01 | Region batch export | Hundreds of files from markers or clips | 12 | A |
| ✅ | GAM-02 | Naming templates | Prefix, category, number, variation | 12 | A |
| ✅ | GAM-03 | Variation maker | Random pitch, level, timing and layers from a saved seed | 12 | A |
| ✅ | GAM-04 | Seamless loop maker | Zero crossings, crossfade, loop points in the WAV | 12 | A |
| ✅ | GAM-05 | Random container preview | Audition variations as a game would | 12 | B |
| ✅ | GAM-06 | Layer crossfade preview | Drive layers from one parameter | 12 | B |
| ✅ | GAM-07 | Wwise import sheet | Tab-delimited | 12 | B |
| ✅ | GAM-08 | FMOD-ready folders | Organised by event | 12 | B |
| ✅ | GAM-09 | Asset loudness matching | By category | 12 | B |

## 17. Collaboration (optional)

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ☐ | COL-01 | Accounts and cloud sessions | Needs hosting budget | 13 | B |
| ☐ | COL-02 | Share link | View, comment or edit | 13 | B |
| ☐ | COL-03 | Timestamped comments | On audio and picture | 13 | B |
| 🟡 | COL-04 | Version history | Compare and restore <br>_Backups can be browsed and restored. No side-by-side compare_ | 13 | B |
| ☐ | COL-05 | Live co-editing | With track locking | 13 | C |
| ☐ | COL-06 | Remote recording | Local capture, uploaded afterwards | 13 | C |

## 18. Interface and settings

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | UIX-01 | Command search | Run anything by name | 0 | A |
| ✅ | UIX-02 | Undo and redo | Everywhere | 0 | A |
| ✅ | UIX-03 | Shortcut presets and editor | Pro Tools-style, conflicts shown | 1 | A |
| ✅ | UIX-04 | Dark and light themes | With contrast and meter colour options | 1 | A |
| ✅ | UIX-05 | Window layouts | Save and recall | 4 | A |
| ✅ | UIX-06 | System usage | Audio load, dropouts, storage, latency | 1 | A |
| ✅ | UIX-07 | Audio settings | Output device where supported, buffer preference | 1 | A |
| ✅ | UIX-08 | Edit and Mix window switch | Single key | 3 | A |
| ✅ | UIX-09 | Tooltips with shortcuts | Can be turned off | 1 | A |
| 🟡 | UIX-10 | Keyboard and screen reader access | All core actions <br>_Controls are named and the shell works by keyboard. Timeline editing by screen reader is not solved_ | 14 | A |
| ☐ | UIX-11 | Touch and pen | Tablet editing, no phone editing | 14 | B |
| ✅ | UIX-12 | Installable and offline | After first load | 14 | A |
| ✅ | UIX-13 | Demo session, tutorial and manual | With searchable help | 14 | A |
| ☐ | UIX-14 | Translations | Text kept separate from the start | 14 | B |
