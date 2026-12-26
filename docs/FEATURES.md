# Feature checklist

Every planned feature, grouped by area. Build order is in [ROADMAP.md](../ROADMAP.md).

**Priority**

- **A:** needed for the phase to count as finished
- **B:** planned, and can slip without blocking the phase
- **C:** stretch or research, and may be dropped

**Phase** is when it gets built. ✅ works, and links to a test that covers it (hover for its name). 🟡 partly there. ☐ not built.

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
| ✅ | SES-01 | New session | Name, sample rate, bit depth, frame rate, start timecode, location <br>[shell](../tests/e2e/shell.spec.ts "a new session starts fresh, reload goes back to it, and Home can be kept") | 1 | A |
| ✅ | SES-02 | Sample rates | 44.1, 48, 88.2 and 96 kHz <br>[gaps](../tests/e2e/gaps.spec.ts "templates and sample rates make working sessions") | 1 | A |
| ✅ | SES-03 | High sample rates | 176.4 and 192 kHz where the device allows <br>[highrate](../tests/e2e/highrate.spec.ts "a ${rate / 1000} kHz session streams, records, processes and bounces") | 1 | B |
| ✅ | SES-04 | Bit depths | 16-bit, 24-bit and 32-bit float files <br>[io](../tests/e2e/io.spec.ts "every format is valid, tagged and the right length") | 1 | A |
| ✅ | SES-05 | Save, Save As, Save Copy In | Copy can include or exclude audio <br>[io](../tests/e2e/io.spec.ts "archives, copies, folders and DAWproject come back the same") | 1 | A |
| ✅ | SES-06 | Autosave and crash recovery | Continuous edit log plus timed backups <br>[safety](../tests/e2e/safety.spec.ts "a crash halfway through a save opens the newest copy, and a lost info file is rebuilt") | 1 | A |
| ✅ | SES-07 | Reopen recent | List with last-opened date <br>[shell](../tests/e2e/shell.spec.ts "a new session starts fresh, reload goes back to it, and Home can be kept") | 1 | A |
| ✅ | SES-08 | Session templates | Music, post, podcast, sound design, blank <br>[gaps](../tests/e2e/gaps.spec.ts "templates and sample rates make working sessions") | 1 | B |
| ✅ | SES-09 | Archive and restore | Single file with all media <br>[safety](../tests/e2e/safety.spec.ts "files with the same name keep their own audio through an archive") | 7 | A |
| ✅ | SES-10 | Import session data | Bring chosen tracks, routing or plugins from another session <br>[io](../tests/e2e/io.spec.ts "imports tracks, conforms an EDL, relinks, reports, restores a backup and clears unused audio") | 7 | B |
| ✅ | SES-11 | Revert to backup | Browse saves by time <br>[io](../tests/e2e/io.spec.ts "imports tracks, conforms an EDL, relinks, reports, restores a backup and clears unused audio") | 1 | B |
| ✅ | SES-12 | Session notes | Free text and per-track comments <br>[workspace](../tests/e2e/workspace.spec.ts "demo session, manual, shortcut sheet and notes") | 1 | B |

### Media

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | SES-13 | Import audio | WAV, AIFF, FLAC, MP3, AAC, Ogg <br>[formats](../tests/e2e/formats.spec.ts "imports awkward real files correctly") | 1 | A |
| ✅ | SES-14 | Drag and drop | To the timeline, a track, or the clip list <br>[highrate](../tests/e2e/highrate.spec.ts "dragging from the clip list places clips on the timeline"), [editing](../tests/e2e/editing.spec.ts "navigation: zoom, presets, overview, rulers, pin, reorder, resize, drop files, tempo") | 1 | A |
| ✅ | SES-15 | Sample rate conversion | High quality, on import <br>[pcm](../tests/unit/pcm.test.ts "converts rates identically in any chunk size, and matches the plain filter") | 1 | A |
| ✅ | SES-16 | Broadcast WAV timestamps | Read and write the original position <br>[post](../tests/unit/post.test.ts "WAV round-trips with loop points and timestamp") | 1 | A |
| ✅ | SES-17 | iXML and field recorder metadata | Scene, take, channel names <br>[formats](../tests/e2e/formats.spec.ts "a field recorder file names its tracks") | 7 | B |
| ✅ | SES-18 | Clip list | Search, sort, rename, find on timeline <br>[workspace](../tests/e2e/workspace.spec.ts "clip list inserts, finds, renames in bulk, removes unused") | 1 | A |
| ✅ | SES-19 | Media browser | Preview folders in time with the session, tags, favourites <br>[workspace](../tests/e2e/workspace.spec.ts "media browser reads folders and matches tempo") | 3 | B |
| ✅ | SES-20 | Batch rename | Find, replace, number, prefix <br>[workspace](../tests/e2e/workspace.spec.ts "clip list inserts, finds, renames in bulk, removes unused") | 3 | B |
| ✅ | SES-21 | Relink missing files | Search by name, length and content <br>[io](../tests/e2e/io.spec.ts "imports tracks, conforms an EDL, relinks, reports, restores a backup and clears unused audio") | 1 | A |
| ✅ | SES-22 | Remove unused | Lists what goes before deleting <br>[io](../tests/e2e/io.spec.ts "imports tracks, conforms an EDL, relinks, reports, restores a backup and clears unused audio") | 3 | B |
| ✅ | SES-23 | Storage meter | Space used and left, with warnings <br>[gaps](../tests/e2e/gaps.spec.ts "running out of storage is reported and loses nothing") | 1 | A |
| ✅ | SES-24 | Save to real folder | Chrome and Edge <br>[io](../tests/e2e/io.spec.ts "archives, copies, folders and DAWproject come back the same") | 1 | A |

## 2. Transport and navigation

### Transport

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | TRN-01 | Play, stop, return to zero | Spacebar control <br>[transport](../tests/e2e/transport.spec.ts "playing is shown only once it is true: no answer, cancel, blocked sound and retry") | 1 | A |
| ✅ | TRN-02 | Fast forward and rewind | Buttons and keys <br>[transport](../tests/e2e/transport.spec.ts "J, K and L shuttle from any focus except text fields") | 1 | A |
| ✅ | TRN-03 | Loop playback | Seamless at any length <br>[transport](../tests/e2e/transport.spec.ts "the loop follows a new selection while playing, without a gap"), [wait](../tests/unit/wait.test.ts "moving a loop at sample `at` keeps the place it is taken at") | 1 | A |
| ✅ | TRN-04 | Pre-roll and post-roll | Set by time or bars <br>[workspace](../tests/e2e/workspace.spec.ts "shuttle, pre-roll, post-roll and play range") | 1 | A |
| ✅ | TRN-05 | Insertion follows playback | On or off <br>[gaps](../tests/e2e/gaps.spec.ts "transport: cursor follows playback, count-in, scrolling, zoom toggle") | 3 | A |
| ✅ | TRN-06 | Dynamic transport | Play range separate from edit selection <br>[workspace](../tests/e2e/workspace.spec.ts "shuttle, pre-roll, post-roll and play range") | 3 | B |
| ✅ | TRN-07 | Half-speed and variable-speed playback | Forward and reverse shuttle <br>[transport](../tests/e2e/transport.spec.ts "J, K and L shuttle from any focus except text fields") | 3 | B |
| ✅ | TRN-08 | Numeric keypad transport | Pro Tools-style <br>[workspace](../tests/e2e/workspace.spec.ts "memory locations: add, recall, keypad, track markers, text") | 1 | B |

### Counters, rulers and locations

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | TRN-09 | Main and sub counters | Bars and beats, min:sec, timecode, samples, feet and frames <br>[engine](../tests/unit/engine.test.ts "round-trips timecode at every rate, and drop-frame matches the clock") | 1 | A |
| ✅ | TRN-10 | Rulers | Show or hide each time format <br>[editing](../tests/e2e/editing.spec.ts "navigation: zoom, presets, overview, rulers, pin, reorder, resize, drop files, tempo") | 1 | A |
| ✅ | TRN-11 | Type to locate | Enter a position in any format <br>[lanes-ui](../tests/e2e/lanes-ui.spec.ts "typing a far position scrolls there, nonsense says so") | 1 | A |
| ✅ | TRN-12 | Markers | Named, coloured, numbered <br>[lanes-ui](../tests/e2e/lanes-ui.spec.ts "markers: double-click adds, right-click deletes, recalling is no edit") | 3 | A |
| ✅ | TRN-13 | Memory locations | Store selection, zoom, track visibility and groups <br>[workspace](../tests/e2e/workspace.spec.ts "memory locations: add, recall, keypad, track markers, text") | 3 | A |
| ✅ | TRN-14 | Track markers | Markers belonging to one track <br>[workspace](../tests/e2e/workspace.spec.ts "memory locations: add, recall, keypad, track markers, text") | 3 | B |
| ✅ | TRN-15 | Marker lists | Import and export as text <br>[workspace](../tests/e2e/workspace.spec.ts "memory locations: add, recall, keypad, track markers, text") | 3 | B |
| ✅ | TRN-16 | Zoom | Horizontal, vertical, waveform, to selection, to fit <br>[editing](../tests/e2e/editing.spec.ts "navigation: zoom, presets, overview, rulers, pin, reorder, resize, drop files, tempo") | 1 | A |
| ✅ | TRN-17 | Zoom presets and toggle | Five slots and a toggle <br>[gaps](../tests/e2e/gaps.spec.ts "transport: cursor follows playback, count-in, scrolling, zoom toggle") | 3 | A |
| ✅ | TRN-18 | Scrolling modes | None, page, continuous <br>[gaps](../tests/e2e/gaps.spec.ts "transport: cursor follows playback, count-in, scrolling, zoom toggle") | 1 | A |
| ✅ | TRN-19 | Universe view | Whole-session overview <br>[editing](../tests/e2e/editing.spec.ts "navigation: zoom, presets, overview, rulers, pin, reorder, resize, drop files, tempo") | 3 | B |
| ✅ | TRN-20 | Track pin | Keep chosen tracks at the top of the window <br>[editing](../tests/e2e/editing.spec.ts "navigation: zoom, presets, overview, rulers, pin, reorder, resize, drop files, tempo") | 3 | B |

## 3. Tracks

### Types

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | TRK-01 | Audio track | Mono and stereo, multichannel in Phase 9 <br>[core](../tests/e2e/core.spec.ts "plays, streams, meters, loops, renders and survives reload") | 1 | A |
| ✅ | TRK-02 | Aux input | Effects returns and submixes <br>[mixer](../tests/e2e/mixer.spec.ts "mix window controls change the session and the sound") | 4 | A |
| ✅ | TRK-03 | Master fader | Controls an output or bus <br>[surround](../tests/unit/surround.test.ts "sends from a panned track keep their speakers, and masters control every channel") | 4 | A |
| ✅ | TRK-04 | VCA master | Controls a group without passing audio <br>[mixer](../tests/e2e/mixer.spec.ts "groups, VCA, folders and track commands") | 4 | A |
| ✅ | TRK-05 | Basic and routing folders | Nested <br>[mixer](../tests/e2e/mixer.spec.ts "groups, VCA, folders and track commands") | 4 | B |
| ✅ | TRK-06 | MIDI track | Sends to an instrument or device <br>[expression](../tests/e2e/expression.spec.ts "a MIDI track plays an outside device in time, and stopping lets every note go") | 8 | A |
| ✅ | TRK-07 | Instrument track | MIDI and audio in one <br>[midi](../tests/e2e/midi.spec.ts "every instrument plays through the mixer, sampler slices play back in time, devices map") | 8 | A |
| ✅ | TRK-08 | Video track | See section VID <br>[video](../tests/e2e/video.spec.ts "trim, move, gaps, two tracks, cuts, proxy, compare, bad files") | 2 | A |

### Management

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | TRK-09 | Create, duplicate, delete, reorder | Including several at once <br>[shell](../tests/e2e/shell.spec.ts "select all and delete says what went and Undo in the message brings it back exactly") | 1 | A |
| ✅ | TRK-10 | Name and colour | Palette plus custom <br>[coverage](../tests/e2e/coverage.spec.ts "track colour, hide and show from the Track menu") | 1 | A |
| ✅ | TRK-11 | Mute and solo | Solo in place, solo safe, exclusive solo <br>[gaps](../tests/e2e/gaps.spec.ts "solo safe, time lock, replace clip, automation preview, capture and match") | 1 | A |
| ✅ | TRK-12 | Listen modes | After-fader and pre-fader listen <br>[mixer](../tests/e2e/mixer.spec.ts "solo buttons can listen after or before the fader, leaving the mix alone") | 4 | B |
| ✅ | TRK-13 | Track height | Micro to fit-to-window <br>[editing](../tests/e2e/editing.spec.ts "navigation: zoom, presets, overview, rulers, pin, reorder, resize, drop files, tempo") | 1 | A |
| ✅ | TRK-14 | Show and hide | Track list with search and filters <br>[coverage](../tests/e2e/coverage.spec.ts "track colour, hide and show from the Track menu") | 3 | A |
| ✅ | TRK-15 | Make inactive | Frees processing and keeps settings <br>[coverage](../tests/e2e/coverage.spec.ts "an inactive track is silent and keeps its settings") | 4 | A |
| ✅ | TRK-16 | Freeze | Temporary render <br>[mixer](../tests/e2e/mixer.spec.ts "freeze and commit null against the live mix, ${auto ? 'fader automated' : 'static fader'}") | 4 | A |
| ✅ | TRK-17 | Commit | Permanent render to a new track <br>[mixer](../tests/e2e/mixer.spec.ts "freeze and commit null against the live mix, ${auto ? 'fader automated' : 'static fader'}") | 4 | A |
| ✅ | TRK-18 | Track presets | Save the whole channel <br>[mixer](../tests/unit/mixer.test.ts "snapshots, presets, deletion and paste") | 4 | B |
| ✅ | TRK-19 | Sample or tick timebase | Per track <br>[midi](../tests/unit/midi.test.ts "tempo changes move tick-based clips and leave sample-based ones") | 1 | A |

## 4. Editing

### Modes and tools

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | EDT-01 | Slip mode | Free movement <br>[editing](../tests/e2e/editing.spec.ts "smart tool trims, fades, moves, selects and crossfades with the mouse") | 3 | A |
| ✅ | EDT-02 | Grid mode | Absolute and relative <br>[editing](../tests/e2e/editing.spec.ts "grid, relative grid, shuffle and spot modes") | 3 | A |
| ✅ | EDT-03 | Shuffle mode | Clips close up and push along <br>[clips-ui](../tests/e2e/clips-ui.spec.ts "shuffle takes a group and its automation along") | 3 | A |
| ✅ | EDT-04 | Spot mode | Place by typed position or original timestamp <br>[editing](../tests/e2e/editing.spec.ts "grid, relative grid, shuffle and spot modes") | 3 | A |
| ✅ | EDT-05 | Zoomer tool | Click and drag <br>[coverage](../tests/e2e/coverage.spec.ts "Zoomer tool: click zooms in, Alt-click out, a drag fits what was dragged") | 3 | A |
| ✅ | EDT-06 | Trim tool | Standard, time stretch and loop <br>[editing](../tests/e2e/editing.spec.ts "loop trim, groups, lock, mute, repeat, insert time, history, waveform repair, scrub") | 3 | A |
| ✅ | EDT-07 | Selector tool | With linked track selection <br>[clips-ui](../tests/e2e/clips-ui.spec.ts "a click selects the clip with Smart, Selector and Grabber, and Edit commands follow") | 3 | A |
| ✅ | EDT-08 | Grabber tool | Time, separation and object <br>[clips-ui](../tests/e2e/clips-ui.spec.ts "a click selects the clip with Smart, Selector and Grabber, and Edit commands follow") | 3 | A |
| ✅ | EDT-09 | Smart Tool | Trim, select, grab and fade by cursor position <br>[editing](../tests/e2e/editing.spec.ts "smart tool trims, fades, moves, selects and crossfades with the mouse") | 3 | A |
| ✅ | EDT-10 | Pencil tool | Draw automation and repair waveforms <br>[editing](../tests/e2e/editing.spec.ts "clip gain, gain line, automation lanes and drawing") | 3 | B |
| ✅ | EDT-11 | Scrub tool | Audible scrub with picture <br>[editing](../tests/e2e/editing.spec.ts "loop trim, groups, lock, mute, repeat, insert time, history, waveform repair, scrub") | 3 | B |

### Clip editing

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | EDT-12 | Cut, copy, paste, duplicate, repeat | Including special paste for automation <br>[clips-ui](../tests/e2e/clips-ui.spec.ts "duplicate, copy and paste work after every way of selecting") | 3 | A |
| ✅ | EDT-13 | Separate and heal | At selection, grid or transients <br>[editing](../tests/unit/editing.test.ts "heals back into one clip") | 3 | A |
| ✅ | EDT-14 | Trim to selection or insertion | Start and end <br>[editing](../tests/e2e/editing.spec.ts "keyboard editing: clipboard, separate, heal, nudge, trim, transients, undo everything") | 3 | A |
| ✅ | EDT-15 | Nudge | Set value in any time format <br>[editing](../tests/e2e/editing.spec.ts "keyboard editing: clipboard, separate, heal, nudge, trim, transients, undo everything") | 3 | A |
| ✅ | EDT-16 | Slip contents | Move audio inside a fixed clip <br>[editing](../tests/unit/editing.test.ts "slips contents inside a fixed clip") | 3 | A |
| ✅ | EDT-17 | Sync points | Align by a point inside the clip <br>[coverage](../tests/e2e/coverage.spec.ts "sync points and clip ends snap to the insertion") | 3 | A |
| ✅ | EDT-18 | Snap to start, sync point or end | Relative to playhead or another clip <br>[coverage](../tests/e2e/coverage.spec.ts "sync points and clip ends snap to the insertion") | 3 | A |
| ✅ | EDT-19 | Mute and lock clips | Edit lock and time lock <br>[gaps](../tests/e2e/gaps.spec.ts "solo safe, time lock, replace clip, automation preview, capture and match") | 3 | A |
| ✅ | EDT-20 | Clip groups | Nested, with ungroup and regroup <br>[editing](../tests/unit/editing.test.ts "groups nest, ungroup and regroup") | 3 | A |
| ✅ | EDT-21 | Clip looping | Trim to any repeat count <br>[editing](../tests/unit/editing.test.ts "loops, then unloops to identical audio") | 3 | A |
| ✅ | EDT-22 | Consolidate | Render to one file <br>[editing](../tests/e2e/editing.spec.ts "processing makes new audio: reverse, normalise, consolidate, transients, strip silence") | 3 | A |
| ✅ | EDT-23 | Reverse, invert, normalise, DC removal | Rendered, original kept <br>[editing](../tests/e2e/editing.spec.ts "processing makes new audio: reverse, normalise, consolidate, transients, strip silence") | 3 | B |
| ✅ | EDT-24 | Tab to Transient | Forward, back and select between <br>[editing](../tests/e2e/editing.spec.ts "keyboard editing: clipboard, separate, heal, nudge, trim, transients, undo everything") | 3 | A |
| ✅ | EDT-25 | Strip Silence | Threshold, padding and preview <br>[editing](../tests/unit/editing.test.ts "strips silence with padding") | 3 | A |
| ✅ | EDT-26 | Insert silence and cut time | All tracks, including tempo and markers <br>[editing](../tests/unit/editing.test.ts "inserts and cuts time everywhere, tempo and markers included") | 3 | B |
| ✅ | EDT-27 | Edit and mix groups | Shared or separate, quick suspend <br>[mixer](../tests/e2e/mixer.spec.ts "groups, VCA, folders and track commands") | 3 | A |
| ✅ | EDT-28 | Undo history | Named list, jump to any step <br>[editing](../tests/e2e/editing.spec.ts "loop trim, groups, lock, mute, repeat, insert time, history, waveform repair, scrub") | 3 | A |
| ✅ | EDT-29 | Replace clip | Swap all matching clips <br>[clips](../tests/e2e/clips.spec.ts "replace swaps every matching clip at once") | 3 | B |
| ✅ | EDT-30 | Clip effects | Gain, EQ and dynamics saved on the clip <br>[clips](../tests/e2e/clips.spec.ts "clip effects are heard live exactly as they bounce, and undo") | 3 | B |

### Fades and gain

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | EDT-31 | Fade in, out and crossfade | Equal power, equal gain, S-curve, custom <br>[editing](../tests/unit/editing.test.ts "equal-gain crossfade over continuous audio is seamless") | 3 | A |
| ✅ | EDT-32 | Batch fades | Across many clips <br>[editing](../tests/unit/editing.test.ts "batches fades and crossfades") | 3 | A |
| ✅ | EDT-33 | Automatic edge fades | Click prevention <br>[engine](../tests/unit/engine.test.ts "renders the same at any block size, with loops and fades") | 3 | A |
| ✅ | EDT-34 | Clip gain | Static and line, follows the clip <br>[editing](../tests/e2e/editing.spec.ts "clip gain, gain line, automation lanes and drawing") | 3 | A |
| ✅ | EDT-35 | Convert clip gain and volume automation | Both directions <br>[editing](../tests/unit/editing.test.ts "converts clip gain to automation and back") | 3 | B |

### Playlists and comping

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | EDT-36 | Alternate playlists | Unlimited per track <br>[editing](../tests/e2e/editing.spec.ts "playlists: new, view, swipe comp, rate, audition") | 3 | A |
| ✅ | EDT-37 | Playlist view | Audition and promote by selection <br>[editing](../tests/e2e/editing.spec.ts "playlists: new, view, swipe comp, rate, audition") | 3 | A |
| ✅ | EDT-38 | Take ratings | Filter by rating <br>[editing](../tests/e2e/editing.spec.ts "playlists: new, view, swipe comp, rate, audition") | 3 | A |
| ✅ | EDT-39 | Quick swipe comping | Drag across takes with automatic crossfades <br>[editing](../tests/unit/editing.test.ts "comps takes") | 3 | B |
| ✅ | EDT-40 | Target playlists | Send chosen parts to a named comp <br>[clips](../tests/e2e/clips.spec.ts "target playlist collects chosen parts from several takes") | 3 | B |

## 5. Recording

### Input

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | REC-01 | Device and channel selection | Per track <br>[record](../tests/e2e/record.spec.ts "records the device, with processing off, and shows real capabilities") | 5 | A |
| ✅ | REC-02 | Input capability check | Shows real channel count, rate and processing state <br>[record](../tests/e2e/record.spec.ts "records the device, with processing off, and shows real capabilities") | 5 | A |
| ✅ | REC-03 | Record arm and input monitoring | Auto and input-only <br>[coverage](../tests/e2e/coverage.spec.ts "an armed track shows its level before recording, Hear input lets it through, processing is off") | 5 | A |
| ✅ | REC-04 | Voice processing off | Requested and verified <br>[coverage](../tests/e2e/coverage.spec.ts "an armed track shows its level before recording, Hear input lets it through, processing is off") | 5 | A |
| ✅ | REC-05 | Input meters and clip hold | Before recording starts <br>[coverage](../tests/e2e/coverage.spec.ts "an armed track shows its level before recording, Hear input lets it through, processing is off") | 5 | A |
| ✅ | REC-06 | Latency calibration | Loopback measurement per device <br>[record](../tests/e2e/record.spec.ts "calibration lines recordings up to within 1 ms; punch keeps the rest") | 5 | A |
| ✅ | REC-07 | Manual record offset | In samples or ms <br>[record](../tests/e2e/record.spec.ts "calibration lines recordings up to within 1 ms; punch keeps the rest") | 5 | B |
| 🟡 | REC-08 | More than two inputs | If the browser and device expose them <br>_Up to 8 channels are coded. Never tried on a real interface_ | 5 | C |

### Modes

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | REC-09 | Standard record | New file per pass <br>[record](../tests/e2e/record.spec.ts "records the device, with processing off, and shows real capabilities") | 5 | A |
| ✅ | REC-10 | Punch in and out | By selection, with pre-roll <br>[record](../tests/e2e/record.spec.ts "calibration lines recordings up to within 1 ms; punch keeps the rest") | 5 | A |
| ✅ | REC-11 | QuickPunch | Punch on the fly during playback <br>[record](../tests/e2e/record.spec.ts "loop record makes a take per pass, QuickPunch and bus recording work") | 5 | A |
| ✅ | REC-12 | Loop record | Each pass becomes a take <br>[record](../tests/e2e/record.spec.ts "loop record makes a take per pass, QuickPunch and bus recording work") | 5 | A |
| ✅ | REC-13 | TrackPunch | Arm and punch individual tracks <br>[record](../tests/e2e/record.spec.ts "TrackPunch arms one track mid-pass; destructive replaces the file") | 5 | B |
| ✅ | REC-14 | Destructive record | Explicit opt-in with a warning <br>[record](../tests/e2e/record.spec.ts "TrackPunch arms one track mid-pass; destructive replaces the file") | 5 | B |
| ✅ | REC-15 | Click and count-in | Own sounds and routing <br>[click](../tests/e2e/click.spec.ts "click plays through its own track on every beat, counts in, and stays out of bounces") | 5 | A |
| ✅ | REC-16 | Disk-safe recording | At most one second lost in a crash <br>[record](../tests/e2e/record.spec.ts "a take survives the page being killed") | 5 | A |
| ✅ | REC-17 | Retrospective record | Capture recent MIDI already played. Audio while armed <br>[click](../tests/e2e/click.spec.ts "armed inputs are kept while playing and can be captured afterwards, in place") | 5 | B |
| ✅ | REC-18 | Bus recording | Print any bus to a track <br>[record](../tests/e2e/record.spec.ts "loop record makes a take per pass, QuickPunch and bus recording work") | 5 | B |
| ✅ | REC-19 | Talkback and listenback | With dim <br>[mixer](../tests/e2e/mixer.spec.ts "cue mix on a second device, talkback with dim, listenback and speaker switching") | 5 | B |

## 6. Mixing and routing

### Mix window

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | MIX-01 | Channel strips | Narrow and wide <br>[mixer](../tests/e2e/mixer.spec.ts "mix window controls change the session and the sound") | 4 | A |
| ✅ | MIX-02 | Volume fader | -inf to +12 dB, fine adjust, type a value <br>[mixer](../tests/unit/mixer.test.ts "round-trips fader positions and is monotonic") | 1 | A |
| ✅ | MIX-03 | Pan | Stereo dual pan, selectable pan law <br>[surround](../tests/unit/surround.test.ts "pan laws") | 1 | A |
| ✅ | MIX-04 | Ten inserts per track | Drag to move, copy or reorder <br>[mixer](../tests/unit/mixer.test.ts "moves inserts with their automation, copies without disturbing the original") | 4 | A |
| ✅ | MIX-05 | Ten sends per track | Pre or post fader, with pan and mute <br>[mixer](../tests/e2e/mixer.spec.ts "mix window controls change the session and the sound") | 4 | A |
| ✅ | MIX-06 | Sends on faders | Mix a cue across all tracks <br>[mixer](../tests/e2e/mixer.spec.ts "mix window controls change the session and the sound") | 4 | A |
| ✅ | MIX-07 | Meters | Peak, RMS, VU, K-scales, with hold and clip <br>[effects](../tests/e2e/effects.spec.ts "loudness meter reads a known tone on the master") | 1 | A |
| ✅ | MIX-08 | Gain reduction meters | On each channel <br>[mixer](../tests/e2e/mixer.spec.ts "sidechain from a bus drives gain reduction on the channel meter") | 4 | B |
| ✅ | MIX-09 | Mixer snapshots | Store and compare <br>[mixer](../tests/unit/mixer.test.ts "snapshots, presets, deletion and paste") | 4 | B |
| ✅ | MIX-10 | Copy channel settings | All or chosen parts <br>[mixer](../tests/unit/mixer.test.ts "snapshots, presets, deletion and paste") | 4 | A |
| ✅ | MIX-11 | Spill | Show only the members of a VCA or folder <br>[mixer](../tests/e2e/mixer.spec.ts "groups, VCA, folders and track commands") | 4 | B |

### Routing

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | MIX-12 | Buses | Internal and output, named <br>[coverage](../tests/e2e/coverage.spec.ts "buses: named in I/O setup, and every curve shape plays as drawn") | 4 | A |
| ✅ | MIX-13 | I/O setup | Inputs, outputs and buses, with saved layouts <br>[mixer](../tests/e2e/mixer.spec.ts "extra outputs, manual delay, pan law and drum pad outputs from the interface") | 4 | A |
| ✅ | MIX-14 | Sidechain | From any bus or track <br>[mixer](../tests/e2e/mixer.spec.ts "sidechain from a bus drives gain reduction on the channel meter") | 4 | A |
| ✅ | MIX-15 | Multiple outputs per track | Main plus extra destinations <br>[surround](../tests/unit/surround.test.ts "plays into several outputs at once, each compensated") | 4 | A |
| ✅ | MIX-16 | Automatic delay compensation | All paths, with a readout per track <br>[engine](../tests/unit/engine.test.ts "nulls below -120 dBFS across paths with different latency") | 4 | A |
| ✅ | MIX-17 | Manual delay adjustment | Per track <br>[surround](../tests/unit/surround.test.ts "manual delay moves a track both ways, around delay compensation") | 4 | B |
| ✅ | MIX-18 | Feedback detection | Prevents and explains loops <br>[mixer](../tests/unit/mixer.test.ts "refuses feedback, and routing folders carry their tracks") | 4 | A |
| ✅ | MIX-19 | Control room | Monitor level, dim, mono, mute, alternate speakers <br>[mixer](../tests/e2e/mixer.spec.ts "cue mix on a second device, talkback with dim, listenback and speaker switching") | 4 | B |
| ✅ | MIX-20 | Cue mixes | Separate headphone balances where outputs allow <br>[mixer](../tests/e2e/mixer.spec.ts "cue mix on a second device, talkback with dim, listenback and speaker switching") | 4 | B |

## 7. Automation

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | AUT-01 | Automate everything | Volume, pan, mute, sends and plugin parameters <br>[engine](../tests/unit/engine.test.ts "automates volume and mutes, follows VCA"), [workspace](../tests/unit/workspace.test.ts "is automated") | 4 | A |
| ✅ | AUT-02 | Off, Read, Touch, Latch, Write | Per track <br>[mixer](../tests/e2e/mixer.spec.ts "writes automation in touch, latch, trim and write modes") | 4 | A |
| ✅ | AUT-03 | Touch/Latch and Trim modes | Trim offsets existing moves <br>[mixer](../tests/e2e/mixer.spec.ts "writes automation in touch, latch, trim and write modes") | 4 | B |
| ✅ | AUT-04 | Automation lanes | Several visible per track <br>[lanes-ui](../tests/e2e/lanes-ui.spec.ts "automation lanes, send lanes included, are still there after a reload") | 4 | A |
| ✅ | AUT-05 | Breakpoint editing | Add, drag, thin, cut, copy, paste <br>[editing](../tests/e2e/editing.spec.ts "clip gain, gain line, automation lanes and drawing") | 4 | A |
| ✅ | AUT-06 | Curves | Linear, exponential, S-curve and steps <br>[coverage](../tests/e2e/coverage.spec.ts "buses: named in I/O setup, and every curve shape plays as drawn") | 4 | A |
| ✅ | AUT-07 | Drawing shapes | Free, line, triangle, square, random <br>[editing](../tests/unit/editing.test.ts "draws shapes in range") | 4 | A |
| ✅ | AUT-08 | Follows edits | Moves with clips, or stays put <br>[editing](../tests/unit/editing.test.ts "moves between tracks, trims what is underneath, carries automation") | 4 | A |
| ✅ | AUT-09 | Write to start, end, all or selection | Manual write commands <br>[gaps](../tests/e2e/gaps.spec.ts "automation values are captured and written over a selection") | 4 | B |
| ✅ | AUT-10 | Preview and capture | Try a setting before writing <br>[mixer](../tests/e2e/mixer.spec.ts "automation preview is heard but not written, and AutoMatch glides back") | 4 | B |
| ✅ | AUT-11 | AutoMatch time | Glide back to earlier values <br>[mixer](../tests/e2e/mixer.spec.ts "automation preview is heard but not written, and AutoMatch glides back") | 4 | B |
| ✅ | AUT-12 | Suspend by type | Whole session or one track <br>[mixer](../tests/e2e/mixer.spec.ts "writes automation in touch, latch, trim and write modes") | 4 | B |
| ✅ | AUT-13 | Thinning | Adjustable amount <br>[mixer](../tests/unit/mixer.test.ts "thins within tolerance") | 4 | B |
| ✅ | AUT-14 | Automation modulators | LFO and envelope follower <br>[mods](../tests/unit/mods.test.ts "an LFO moves a fader by its amount in dB, in step with the timeline wherever playback starts") | 4 | C |

## 8. Video

The essential requirement. Core items arrive in Phase 2, before editing and mixing are finished.

### Playback

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | VID-01 | Import video | MP4, MOV and WebM <br>[video](../tests/e2e/video.spec.ts "${name}: 100 random seeks and steps land on the exact frame") | 2 | A |
| ✅ | VID-02 | Codec check on import | Says plainly what will and won't play <br>[video](../tests/e2e/video.spec.ts "trim, move, gaps, two tracks, cuts, proxy, compare, bad files") | 2 | A |
| ✅ | VID-03 | Frame-accurate playback | Locked to the audio clock <br>[video](../tests/e2e/video.spec.ts "picture and sound stay together while playing, through a loop, with edits") | 2 | A |
| ✅ | VID-04 | Frame-accurate scrub and jog | Single-frame steps <br>[video](../tests/e2e/video.spec.ts "${name}: 100 random seeks and steps land on the exact frame") | 2 | A |
| ✅ | VID-05 | Play during loop, record and edit | No audio interruption <br>[video](../tests/e2e/video.spec.ts "picture and sound stay together while playing, through a loop, with edits") | 2 | A |
| ✅ | VID-06 | Quality setting | Full, half, quarter. Frames drop before audio <br>[video](../tests/e2e/video.spec.ts "pull-up, sync offset, quality, rate warning, reopening") | 2 | A |
| ✅ | VID-07 | Sync offset | Frames or ms, saved per display <br>[video](../tests/e2e/video.spec.ts "pull-up, sync offset, quality, rate warning, reopening") | 2 | A |
| ✅ | VID-08 | Proxy files | Lighter version for heavy sources <br>[video](../tests/e2e/video.spec.ts "trim, move, gaps, two tracks, cuts, proxy, compare, bad files") | 2 | B |
| ✅ | VID-09 | ProRes | Add-on decoder <br>[video](../tests/e2e/video.spec.ts "sound with a late start, two sound tracks, VFR and ProRes") | 2 | B |

### Window and timeline

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | VID-10 | Video window | Dock, float, resize, fit <br>[video](../tests/e2e/video.spec.ts "the window itself, both themes") | 2 | A |
| 🟡 | VID-11 | Second monitor and full screen | Remembers its place <br>_Second window works. Full screen has no test_ | 2 | A |
| ✅ | VID-12 | Video track with thumbnails | Frame or block view <br>[video](../tests/e2e/video.spec.ts "the window itself, both themes") | 2 | A |
| ✅ | VID-13 | Extract audio from video | All tracks, in sync <br>[video](../tests/e2e/video.spec.ts "sound with a late start, two sound tracks, VFR and ProRes") | 2 | A |
| ✅ | VID-14 | Move, trim and spot video | To a timecode or frame <br>[video](../tests/e2e/video.spec.ts "trim, move, gaps, two tracks, cuts, proxy, compare, bad files") | 2 | A |
| ✅ | VID-15 | Several clips and video tracks | Switch between cuts <br>[video](../tests/unit/video.test.ts "picks the top track, skips muted ones, leaves gaps black") | 2 | B |
| ✅ | VID-16 | Timecode rates | 23.976, 24, 25, 29.97 and 30 with drop-frame, 50, 59.94, 60 <br>[engine](../tests/unit/engine.test.ts "round-trips timecode at every rate, and drop-frame matches the clock") | 2 | A |
| ✅ | VID-17 | Timecode ruler and session start | Offset, usually 01:00:00:00 <br>[coverage](../tests/e2e/coverage.spec.ts "Foley and spotting lists take cues with timecode, and the session start offsets it") | 2 | A |
| ✅ | VID-18 | Timecode overlay | Position, size and opacity <br>[video](../tests/unit/video.test.ts "writes overlay text") | 2 | A |
| ✅ | VID-19 | Feet and frames | 35 mm <br>[video](../tests/unit/video.test.ts "writes overlay text") | 2 | B |
| ✅ | VID-20 | Frame rate mismatch warning | With pull-up and pull-down options <br>[video](../tests/e2e/video.spec.ts "pull-up, sync offset, quality, rate warning, reopening") | 2 | B |
| ✅ | VID-21 | Scene cut detection | Markers at picture cuts <br>[video](../tests/e2e/video.spec.ts "trim, move, gaps, two tracks, cuts, proxy, compare, bad files") | 9 | B |
| ✅ | VID-22 | Compare two cuts | Side by side or wipe <br>[video](../tests/e2e/video.spec.ts "trim, move, gaps, two tracks, cuts, proxy, compare, bad files") | 9 | B |

### Export

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | VID-23 | Export video with new mix | Copies the picture untouched when possible <br>[video](../tests/e2e/video.spec.ts "exports: untouched copy, trimmed and burnt-in, stems, WebM") | 7 | A |
| ✅ | VID-24 | Re-encode with overlays | H.264, burnt-in timecode <br>[video](../tests/e2e/video.spec.ts "exports: untouched copy, trimmed and burnt-in, stems, WebM") | 7 | B |
| ✅ | VID-25 | Multiple audio tracks | Where the container allows <br>[video](../tests/e2e/video.spec.ts "sound with a late start, two sound tracks, VFR and ProRes") | 7 | B |

## 9. Built-in effects

Each has bypass, presets, A/B, undo, sidechain where useful, and full automation.

### Dynamics

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | FX-01 | Compressor | Peak or RMS, knee, lookahead, mix, sidechain filter <br>[effects](../tests/unit/effects.test.ts "compressor follows its static curve") | 6 | A |
| ✅ | FX-02 | Limiter | True peak, lookahead <br>[effects](../tests/unit/effects.test.ts "limiter never exceeds its true-peak ceiling") | 6 | A |
| ✅ | FX-03 | Gate and expander | Hold, range, hysteresis <br>[effects](../tests/unit/effects.test.ts "gate closes to its range and holds") | 6 | A |
| ✅ | FX-04 | De-esser | Wideband and split <br>[effects](../tests/unit/effects.test.ts "de-esser reduces highs, not lows") | 6 | A |
| ✅ | FX-05 | Multiband compressor | Four bands <br>[effects](../tests/unit/effects.test.ts "multiband splits and sums flat") | 6 | B |
| ✅ | FX-06 | Bus compressor | Stepped controls, own design <br>[effects](../tests/unit/effects.test.ts "bus compressor and transient shaper act") | 6 | B |
| ✅ | FX-07 | Transient shaper | Attack and sustain <br>[effects](../tests/unit/effects.test.ts "bus compressor and transient shaper act") | 6 | B |
| ✅ | FX-08 | Dynamic EQ | Per-band threshold <br>[effects](../tests/unit/effects.test.ts "dynamic EQ cuts only when loud") | 6 | B |

### EQ and filters

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | FX-09 | Parametric EQ | Eight bands with live spectrum <br>[effects](../tests/unit/effects.test.ts "follows the analogue curve at %i Hz") | 6 | A |
| ✅ | FX-10 | High and low-pass filters | 6 to 48 dB per octave <br>[effects](../tests/unit/effects.test.ts "48 dB per octave is really that steep") | 6 | A |
| ✅ | FX-11 | Linear phase EQ | Latency reported <br>[effects](../tests/unit/effects.test.ts "linear phase EQ matches the curve and is symmetric") | 6 | B |
| ✅ | FX-12 | Creative filter | Envelope and LFO <br>[effects](../tests/unit/effects.test.ts "filter resonates at its cutoff") | 6 | B |
| ✅ | FX-13 | EQ match | From a reference <br>[ir](../tests/unit/ir.test.ts "EQ match finds the tonal difference") | 6 | B |
| ✅ | FX-14 | Telephone, radio and speaker effects | Worldising for post <br>[effects](../tests/unit/effects.test.ts "speaker types band-limit") | 6 | A |

### Space and time

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | FX-15 | Algorithmic reverb | Room, hall, plate, chamber <br>[effects](../tests/unit/effects.test.ts "reverb decay matches the knob for every type") | 6 | A |
| ✅ | FX-16 | Convolution reverb | Load your own impulse responses <br>[effects](../tests/unit/effects.test.ts "convolution equals direct convolution, both stages, stereo") | 6 | A |
| ✅ | FX-17 | Delay | Sync, ping-pong, filter, feedback <br>[effects](../tests/unit/effects.test.ts "delay lands on the note at the session tempo") | 6 | A |
| ✅ | FX-18 | Tape and multi-tap delay | Modulation and saturation <br>[effects](../tests/unit/effects.test.ts "tape delay heads and shimmer work, runaway feedback stays bounded") | 6 | B |
| ✅ | FX-19 | Shimmer and freeze | Ambient and drone design <br>[effects](../tests/unit/effects.test.ts "freeze holds and stays stable for a minute") | 6 | B |
| ✅ | FX-20 | Impulse response maker | From a recorded sweep <br>[ir](../tests/unit/ir.test.ts "recovers a known room from a sweep recording") | 6 | B |

### Colour, modulation and pitch

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | FX-21 | Saturation and distortion | Several curves, oversampled <br>[effects](../tests/unit/effects.test.ts "oversampling removes aliasing") | 6 | A |
| ✅ | FX-22 | Bitcrusher | Bit depth and rate <br>[effects](../tests/unit/effects.test.ts "bitcrusher quantises to the right step") | 6 | B |
| ✅ | FX-23 | Chorus, flanger, phaser | Tempo sync <br>[effects](../tests/unit/effects.test.ts "chorus, flanger, phaser change the sound over time") | 6 | A |
| ✅ | FX-24 | Tremolo, auto-pan, ring mod, frequency shifter | Audio-rate where useful <br>[effects](../tests/unit/effects.test.ts "ring mod, tremolo, auto-pan"), [effects](../tests/unit/effects.test.ts "frequency shifter rejects the other sideband") | 6 | B |
| ✅ | FX-25 | Pitch shifter | With formant control <br>[effects](../tests/unit/effects.test.ts "pitch shifter keeps formants in place") | 6 | A |
| ✅ | FX-26 | Vocoder | Internal or external carrier <br>[effects](../tests/unit/effects.test.ts "vocoder imposes the voice envelope") | 6 | B |
| ✅ | FX-27 | Granular processor | Texture design <br>[effects](../tests/unit/effects.test.ts "granular freeze repeats the captured sound") | 6 | B |
| 🟡 | FX-28 | Doppler | Pass-by with path editor <br>_Works with speed and distance controls. No path editor_ | 6 | B |

### Utility and metering

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | FX-29 | Trim | Gain, polarity, channel swap, mono <br>[effects](../tests/unit/effects.test.ts "is transparent when it should be") | 6 | A |
| ✅ | FX-30 | Stereo width and mid/side | With mono bass option <br>[effects](../tests/unit/effects.test.ts "width folds to mono and keeps bass centred") | 6 | A |
| ✅ | FX-31 | Signal generator | Sine, sweep, noise, pips <br>[effects](../tests/unit/effects.test.ts "signal generator levels and frequency") | 6 | A |
| ✅ | FX-32 | Loudness meter | Integrated, short-term, momentary, range, true peak <br>[effects](../tests/unit/effects.test.ts "loudness meets the EBU Tech 3341 cases") | 6 | A |
| ✅ | FX-33 | Spectrum and spectrogram | Adjustable resolution <br>[effects](../tests/unit/effects.test.ts "spectrum, phase and tuner read correctly") | 6 | A |
| ✅ | FX-34 | Phase and correlation | With goniometer <br>[effects](../tests/unit/effects.test.ts "spectrum, phase and tuner read correctly") | 6 | A |
| ✅ | FX-35 | Tuner | Guitar and vocal <br>[effects](../tests/unit/effects.test.ts "spectrum, phase and tuner read correctly") | 6 | B |
| ✅ | FX-36 | Reference player | Level-matched comparison <br>[effects](../tests/unit/effects.test.ts "reference player matches loudness") | 6 | B |

### Rendered processing

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | FX-37 | Apply any effect to a clip | Preview, handles, whole file or selection <br>[process](../tests/e2e/process.spec.ts "effects apply to clips, restoration and spectral edits work from their windows") | 6 | A |
| ✅ | FX-38 | Processing chains | Several effects at once <br>[coverage](../tests/e2e/coverage.spec.ts "a chain of two effects is applied to a clip in order") | 6 | B |
| ✅ | FX-39 | Batch process | Many clips together <br>[coverage](../tests/e2e/coverage.spec.ts "effects process several clips in one go, and one undo brings them all back") | 6 | B |

## 10. MIDI and composition

### Editing

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | MID-01 | Piano roll | Draw, move, trim, velocity, multi-track view <br>[midi](../tests/e2e/midi.spec.ts "piano roll: draw, move, resize, velocity, bend, delete, undo, scale lock") | 8 | A |
| ✅ | MID-02 | Controller lanes | CC, pitch bend, aftertouch <br>[midi](../tests/e2e/midi.spec.ts "piano roll: draw, move, resize, velocity, bend, delete, undo, scale lock") | 8 | A |
| ✅ | MID-03 | Quantise | Grid, strength, swing, tuplets, groove <br>[midi](../tests/unit/midi.test.ts "quantise: strength, swing, tuplets, clip offset, window") | 8 | A |
| ✅ | MID-04 | Input quantise | While recording <br>[expression](../tests/e2e/expression.spec.ts "devices: MPE input, input quantise, per-device offset, clock and output offset") | 8 | B |
| ✅ | MID-05 | Transpose, velocity and duration tools | With scale lock <br>[midi](../tests/unit/midi.test.ts "scale, transpose, legato, velocity, overlap") | 8 | A |
| ✅ | MID-06 | Drum editor and step sequencer | Per-step probability and ratchet <br>[midi](../tests/unit/midi.test.ts "step patterns: ratchet, swing, probability") | 8 | A |
| ✅ | MID-07 | Event list | Exact values <br>[midi](../tests/e2e/midi.spec.ts "MIDI file export and import match, tempo change keeps beats, tools and panels work") | 8 | B |
| ✅ | MID-08 | Notation view | View and print <br>[notation](../tests/e2e/notation.spec.ts "notation follows the clip, selects with the piano roll, edits and prints") | 8 | C |
| ✅ | MID-09 | Merge, replace and loop recording | MIDI <br>[midi](../tests/unit/midi.test.ts "merges, replaces and extends clips") | 8 | A |
| ✅ | MID-10 | MIDI effects | Arpeggiator, chords, scale, humanise, note repeat <br>[midi](../tests/unit/midi.test.ts "arpeggiator, chords, repeat, humanise") | 8 | B |
| ✅ | MID-11 | MPE | Per-note expression <br>[mpe](../tests/unit/mpe.test.ts "${fx}: one note bends while the other holds") | 8 | B |

### Input and sync

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | MID-12 | MIDI devices | Where the browser supports Web MIDI <br>[expression](../tests/e2e/expression.spec.ts "devices: MPE input, input quantise, per-device offset, clock and output offset") | 8 | A |
| ✅ | MID-13 | Computer keyboard as piano | With octave and velocity <br>[midi](../tests/e2e/midi.spec.ts "typing keyboard records into a clip, merges, and captures afterwards") | 8 | A |
| ✅ | MID-14 | MIDI learn | Any parameter <br>[midi](../tests/e2e/midi.spec.ts "every instrument plays through the mixer, sampler slices play back in time, devices map") | 8 | A |
| 🟡 | MID-15 | MIDI clock and MTC | Send. Receiving is experimental <br>_Sends clock and MTC. Never tried with hardware, and doesn't receive_ | 8 | B |
| ✅ | MID-16 | MIDI timing offset | Per device <br>[expression](../tests/e2e/expression.spec.ts "devices: MPE input, input quantise, per-device offset, clock and output offset") | 8 | B |

### Tempo and structure

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | MID-17 | Tempo map | Steps, ramps, tap tempo <br>[engine](../tests/unit/engine.test.ts "tempo ramps invert") | 8 | A |
| ✅ | MID-18 | Metre map | Any time signature <br>[notation](../tests/unit/notation.test.ts "compound and odd metres group by their beats") | 8 | A |
| ✅ | MID-19 | Identify beat | Build tempo from a recording <br>[midi](../tests/unit/midi.test.ts "identify beat puts a bar line on the selection and matches its tempo") | 8 | B |
| ✅ | MID-20 | Key and chord tracks | Guide editing and MIDI effects <br>[midi](../tests/unit/midi.test.ts "chords are detected and written back") | 8 | B |
| ✅ | MID-21 | Arranger track | Reorder song sections <br>[midi](../tests/unit/midi.test.ts "sections reorder and repeat every track") | 8 | B |

## 11. Instruments

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | INS-01 | Subtractive synth | Oscillators, filters, envelopes, LFOs, mod matrix <br>[instruments](../tests/unit/instruments.test.ts "oscillators alias below -60 dB") | 8 | A |
| ✅ | INS-02 | Sampler | Zones, velocity layers, loops, slicing <br>[instruments](../tests/unit/instruments.test.ts "sampler picks zones by key and velocity") | 8 | A |
| ✅ | INS-03 | Drum machine | Pads, choke groups, per-pad outputs <br>[surround](../tests/unit/surround.test.ts "drum pads play into their own buses and leave the main output") | 8 | A |
| ✅ | INS-04 | FM synth | Six operators <br>[instruments](../tests/unit/instruments.test.ts "are in tune within 1 cent") | 8 | B |
| ✅ | INS-05 | Wavetable synth | Import your own tables <br>[instruments](../tests/unit/instruments.test.ts "are in tune within 1 cent") | 8 | B |
| ✅ | INS-06 | Granular synth | From any clip <br>[instruments](../tests/unit/instruments.test.ts "every preset is valid, audible and finite") | 8 | B |
| ✅ | INS-07 | Electric piano and organ | Modelled <br>[instruments](../tests/unit/instruments.test.ts "are in tune within 1 cent") | 8 | B |
| ✅ | INS-08 | SFZ import | Common features first <br>[midi](../tests/unit/midi.test.ts "SFZ regions inherit and name keys") | 8 | C |
| ✅ | INS-09 | Preset browser | Tags, favourites, search <br>[expression](../tests/e2e/expression.spec.ts "preset browser: search, tags, favourites, loading, saving your own") | 8 | A |
| ✅ | INS-10 | Clip launcher | Loop-based sketching <br>[launcher](../tests/e2e/launcher.spec.ts "launched clips start on the exact sample, loop, stop, and record to the timeline as heard") | 8 | B |

## 12. Post-production

### Dialogue and ADR

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | PST-01 | ADR cue list | Character, line, in and out, status, notes <br>[post](../tests/e2e/post.spec.ts "ADR: cues, CSV, streamer, beeps, record two takes and choose one") | 9 | A |
| ✅ | PST-02 | Streamers, beeps and countdown | Drawn over picture <br>[post](../tests/unit/post.test.ts "beeps lead the punch evenly") | 9 | A |
| ✅ | PST-03 | ADR record modes | Rehearse, record, play back, with muted production sound <br>[post](../tests/e2e/post.spec.ts "ADR: cues, CSV, streamer, beeps, record two takes and choose one") | 9 | A |
| ✅ | PST-04 | Take management | Ratings and best take <br>[post](../tests/e2e/post.spec.ts "ADR: cues, CSV, streamer, beeps, record two takes and choose one") | 9 | A |
| ✅ | PST-05 | Cue sheet import and export | CSV and PDF <br>[post](../tests/e2e/post.spec.ts "a cue sheet saves as a real PDF, in any alphabet, for one character") | 9 | B |
| ✅ | PST-06 | Room tone fill | Build a longer bed from a selection <br>[post](../tests/unit/post.test.ts "room tone keeps an even level at any length") | 9 | B |
| ✅ | PST-07 | Dialogue alignment | Match ADR timing to the original <br>[post](../tests/unit/post.test.ts "aligns speech-like bursts") | 9 | C |
| ☐ | PST-08 | Transcription | Searchable, on-device if practical | 9 | C |

### Foley and sound editing

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | PST-09 | Foley cue list | Feet, moves and props by character <br>[coverage](../tests/e2e/coverage.spec.ts "Foley and spotting lists take cues with timecode, and the session start offsets it") | 9 | A |
| ✅ | PST-10 | Spotting list | Notes tied to timecode <br>[coverage](../tests/e2e/coverage.spec.ts "Foley and spotting lists take cues with timecode, and the session start offsets it") | 9 | A |
| ✅ | PST-11 | Field recorder workflow | Find matching channels by timecode <br>[post](../tests/unit/post.test.ts "matches recorder channels by timecode and take") | 9 | B |
| ✅ | PST-12 | Sound library search | Local metadata search and spot to timeline <br>[post](../tests/e2e/post.spec.ts "replacement dialogue lines up and the library searches and spots") | 9 | B |
| ✅ | PST-13 | Conform | Move edits to match a new cut using EDL or AAF <br>[conform](../tests/e2e/conform.spec.ts "conforms from two AAFs, with a dissolve, and from an AAF against an EDL") | 9 | B |
| ✅ | PST-14 | Change list from two videos | Suggested matches to approve <br>[conform](../tests/e2e/conform.spec.ts "works out the new cut from two videos, lets a match be refused, and swaps the picture") | 9 | C |

### Surround and delivery

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | PST-15 | Surround formats | LCR, quad, 5.1, 7.1 <br>[surround](../tests/e2e/surround.spec.ts "bounces surround WAV with the right mask, a fold-down, and AmbiX") | 9 | A |
| ✅ | PST-16 | Immersive bed | 5.1.4 and 7.1.4 <br>[surround](../tests/unit/surround.test.ts "${f.name}: engine matches the maths and keeps constant power") | 9 | B |
| ✅ | PST-17 | Surround panner | Divergence, LFE, automation <br>[surround](../tests/e2e/surround.spec.ts "surround panner, meters and views in both themes") | 9 | A |
| ✅ | PST-18 | Downmix and fold-down | Editable coefficients <br>[surround](../tests/unit/surround.test.ts "folds 5.1 to stereo with the ITU levels and drops the LFE") | 9 | A |
| ✅ | PST-19 | Binaural monitoring | Generic head model, for monitoring only <br>[surround](../tests/unit/surround.test.ts "delays and shades the far ear, mirrors left and right, and only runs when monitoring") | 9 | B |
| ✅ | PST-20 | Ambisonics | First to third order, for VR and games <br>[surround](../tests/unit/surround.test.ts "spherical harmonics are orthogonal with SN3D weights, and FOA points the right way") | 9 | B |
| ✅ | PST-21 | Loudness targets | Editable EBU R128, ATSC A/85 and streaming presets <br>[io](../tests/e2e/io.spec.ts "stems null against the mix, real time matches offline, levels hit their target") | 9 | A |
| ✅ | PST-22 | Loudness report | Pass or fail with timecode of problems <br>[post](../tests/unit/post.test.ts "gates quiet passages and reports where peaks go over") | 9 | A |
| ✅ | PST-23 | Stem setup | Dialogue, music, effects and M&E <br>[post](../tests/e2e/post.spec.ts "stems add up to the mix, loudness report, room tone, conform, channel matching") | 9 | A |
| ☐ | PST-24 | ADM BWF export | Research item. No claim of Dolby approval | 9 | C |

## 13. Time, pitch and restoration

### Time and pitch

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | TPR-01 | Time stretch | Rhythmic, polyphonic, solo, varispeed <br>[process](../tests/unit/process.test.ts "${mode} x${r}: exact length, pitch within 2 cents, level held") | 10 | A |
| ✅ | TPR-02 | Elastic audio | Warp markers and tempo following <br>[procui](../tests/e2e/procui.spec.ts "Elastic changes pitch and length on looped, trimmed and offset clips and undoes exactly") | 10 | A |
| ✅ | TPR-03 | Quantise audio | One track or phase-locked groups <br>[process](../tests/unit/process.test.ts "quantise maps land on the grid") | 10 | A |
| ✅ | TPR-04 | Slice to clips or sampler | From transients <br>[midi](../tests/e2e/midi.spec.ts "every instrument plays through the mixer, sampler slices play back in time, devices map") | 10 | B |
| ✅ | TPR-05 | Vocal pitch editor | Notes, drift, vibrato, formant <br>[process](../tests/unit/process.test.ts "segments notes and moves one without touching the others") | 10 | A |
| ✅ | TPR-06 | Automatic pitch correction | Key, speed, humanise <br>[process](../tests/unit/process.test.ts "flattens vibrato and corrects to a scale") | 10 | B |
| ✅ | TPR-07 | Groove extraction | From audio or MIDI <br>[midi](../tests/unit/midi.test.ts "groove carries timing and velocity") | 10 | B |
| ✅ | TPR-08 | Key and tempo detection | With confidence shown <br>[process](../tests/unit/process.test.ts "tempo"), [process](../tests/unit/process.test.ts "key") | 10 | B |

### Restoration

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | TPR-09 | Broadband noise reduction | Learned profile and adaptive <br>[process](../tests/unit/process.test.ts "learned noise reduction") | 10 | A |
| ✅ | TPR-10 | Hum removal | 50 and 60 Hz with harmonics <br>[process](../tests/unit/process.test.ts "hum: finds 49.97 Hz, cuts it over 35 dB, leaves the voice") | 10 | A |
| ✅ | TPR-11 | De-click and de-clip | With preview of what is removed <br>[process](../tests/unit/process.test.ts "clicks"), [process](../tests/unit/process.test.ts "clipping") | 10 | A |
| ✅ | TPR-12 | De-reverb | Speech first <br>[process](../tests/unit/process.test.ts "reverb tails drop, direct sound stays") | 10 | B |
| ✅ | TPR-13 | Spectral editor | Paint, attenuate, repair <br>[procui](../tests/e2e/procui.spec.ts "Spectral edit says what it changed and undoes exactly") | 10 | B |
| ☐ | TPR-14 | Stem separation | Only with a suitably licensed model that runs locally | 10 | C |

## 14. Export and exchange

### Bounce

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | EXP-01 | Bounce mix | Offline or real time, selection or session <br>[exports](../tests/e2e/exports.spec.ts "every export reports its name and size") | 7 | A |
| ✅ | EXP-02 | Formats | WAV, AIFF, FLAC, MP3, AAC and Opus <br>[io](../tests/e2e/io.spec.ts "every format is valid, tagged and the right length") | 7 | A |
| ✅ | EXP-03 | Several formats at once | From one pass <br>[io](../tests/e2e/io.spec.ts "every format is valid, tagged and the right length") | 7 | A |
| ✅ | EXP-04 | Stems and buses | With or without master processing <br>[stems](../tests/e2e/stems.spec.ts "stems with tracks and buses both ticked gives every file") | 7 | A |
| ✅ | EXP-05 | Track bounce | Aligned to session start or timestamp <br>[stems](../tests/e2e/stems.spec.ts "stems with tracks and buses both ticked gives every file") | 7 | A |
| ✅ | EXP-06 | Dither | TPDF and noise-shaped <br>[io](../tests/unit/io.test.ts "dither removes distortion and shaping moves noise up") | 7 | A |
| ✅ | EXP-07 | Loudness and peak normalising | With a report <br>[io](../tests/e2e/io.spec.ts "stems null against the mix, real time matches offline, levels hit their target") | 7 | A |
| ✅ | EXP-08 | Tails and handles | Automatic tail detection <br>[io](../tests/e2e/io.spec.ts "stems null against the mix, real time matches offline, levels hit their target") | 7 | A |
| ✅ | EXP-09 | Metadata and artwork | Tags, ISRC, broadcast data <br>[io](../tests/e2e/io.spec.ts "every format is valid, tagged and the right length") | 7 | B |
| ✅ | EXP-10 | Naming rules | Track, date, version, number <br>[coverage](../tests/e2e/coverage.spec.ts "bounce names follow their tokens, and an FMOD export makes a folder per event") | 7 | B |
| ✅ | EXP-11 | Bounce queue | Runs while you keep working <br>[stems](../tests/e2e/stems.spec.ts "a finished bounce can be downloaded until the list is cleared") | 7 | B |

### Exchange

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | EXP-12 | AAF import | Clips, fades, gain, handles, with a report of anything skipped <br>[aaf](../tests/e2e/aaf.spec.ts "the dialogs import, report what was skipped, relink and export") | 7 | B |
| ✅ | EXP-13 | AAF export | Embedded or linked media <br>[aafwrite](../tests/unit/aafwrite.test.ts "comes back the same: positions, offsets, fades, gain, mute, timecode, markers and audio") | 7 | B |
| ✅ | EXP-14 | EDL import | For conform <br>[post](../tests/unit/post.test.ts "EDL round-trips, including drop-frame") | 7 | B |
| ✅ | EXP-15 | MIDI file import and export | With tempo and markers <br>[midi](../tests/unit/midi.test.ts "MIDI round trip keeps notes, controllers, tempo, metre and markers") | 8 | A |
| ✅ | EXP-16 | DAWproject | Open exchange format used by several DAWs <br>[exports](../tests/e2e/exports.spec.ts "DAWproject import that fails leaves nothing behind, and imported tracks keep their names"), [io](../tests/e2e/io.spec.ts "archives, copies, folders and DAWproject come back the same") | 7 | C |
| ✅ | EXP-17 | Session report as text | Tracks, clips, plugins, timecode <br>[io](../tests/e2e/io.spec.ts "imports tracks, conforms an EDL, relinks, reports, restores a backup and clears unused audio") | 7 | B |

## 15. Plugins, control and scripting

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | PLG-01 | Web Audio Modules host | Load, automate, save, compensate <br>[workspace](../tests/e2e/workspace.spec.ts "web audio module: null test, automation, state, offline guard") | 11 | A |
| ✅ | PLG-02 | Plugin manager | Approve, disable, search, favourites <br>[workspace](../tests/e2e/workspace.spec.ts "web audio module: null test, automation, state, offline guard") | 11 | A |
| ✅ | PLG-03 | Safe mode | Open a session with plugins off <br>[workspace](../tests/e2e/workspace.spec.ts "web audio module: null test, automation, state, offline guard") | 11 | A |
| ✅ | PLG-04 | Effect scripting | Write an effect in a code panel <br>[safety](../tests/e2e/safety.spec.ts "a script in a session waits for permission, then runs with nothing to reach") | 11 | B |
| ✅ | PLG-05 | Batch scripting | Run commands across a session <br>[workspace](../tests/e2e/workspace.spec.ts "effect scripts, batch scripts and macros") | 11 | B |
| ✅ | PLG-06 | Macros | Record a chain of commands to one key <br>[workspace](../tests/e2e/workspace.spec.ts "effect scripts, batch scripts and macros") | 11 | B |
| ✅ | PLG-07 | Mackie Control | Faders, transport, meters, banks <br>[workspace](../tests/e2e/workspace.spec.ts "mackie control") | 11 | B |
| ☐ | PLG-08 | Remote control page | Phone or tablet on the same network | 11 | C |
| ☐ | PLG-09 | Native helper app | Possible route to better latency and real plugins. Separate project | 11 | C |

## 16. Game audio

| Done | ID | Feature | Detail | Phase | Priority |
|---|---|---|---|---|---|
| ✅ | GAM-01 | Region batch export | Hundreds of files from markers or clips <br>[post](../tests/e2e/post.spec.ts "game audio: variations, loops and a Wwise export") | 12 | A |
| ✅ | GAM-02 | Naming templates | Prefix, category, number, variation <br>[post](../tests/unit/post.test.ts "names, numbers per group and finds clashes") | 12 | A |
| ✅ | GAM-03 | Variation maker | Random pitch, level, timing and layers from a saved seed <br>[post](../tests/unit/post.test.ts "variations repeat from a seed and stay in range") | 12 | A |
| ✅ | GAM-04 | Seamless loop maker | Zero crossings, crossfade, loop points in the WAV <br>[post](../tests/unit/post.test.ts "makes loops with no jump at the seam") | 12 | A |
| ✅ | GAM-05 | Random container preview | Audition variations as a game would <br>[post](../tests/unit/post.test.ts "random container respects weights and no-repeat") | 12 | B |
| ✅ | GAM-06 | Layer crossfade preview | Drive layers from one parameter <br>[post](../tests/unit/post.test.ts "layer crossfade keeps constant power") | 12 | B |
| ✅ | GAM-07 | Wwise import sheet | Tab-delimited <br>[post](../tests/unit/post.test.ts "writes the Wwise tab-delimited format") | 12 | B |
| ✅ | GAM-08 | FMOD-ready folders | Organised by event <br>[coverage](../tests/e2e/coverage.spec.ts "bounce names follow their tokens, and an FMOD export makes a folder per event") | 12 | B |
| ✅ | GAM-09 | Asset loudness matching | By category <br>[post](../tests/e2e/post.spec.ts "game audio: variations, loops and a Wwise export") | 12 | B |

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
| ✅ | UIX-01 | Command search | Run anything by name <br>[shell](../tests/e2e/shell.spec.ts "command search knows other words and panels, and says why something is unavailable") | 0 | A |
| ✅ | UIX-02 | Undo and redo | Everywhere <br>[editing](../tests/unit/editing.test.ts "thousands of random edits undo back to the exact start, with valid clips throughout") | 0 | A |
| ✅ | UIX-03 | Shortcut presets and editor | Pro Tools-style, conflicts shown <br>[workspace](../tests/e2e/workspace.spec.ts "shortcuts, layouts, display and preferences persist") | 1 | A |
| ✅ | UIX-04 | Dark and light themes | With contrast and meter colour options <br>[workspace](../tests/e2e/workspace.spec.ts "looks right in both themes") | 1 | A |
| ✅ | UIX-05 | Window layouts | Save and recall <br>[workspace](../tests/e2e/workspace.spec.ts "shortcuts, layouts, display and preferences persist") | 4 | A |
| ✅ | UIX-06 | System usage | Audio load, dropouts, storage, latency <br>[workspace](../tests/e2e/workspace.spec.ts "audio settings, usage and tooltips") | 1 | A |
| ✅ | UIX-07 | Audio settings | Output device where supported, buffer preference <br>[workspace](../tests/e2e/workspace.spec.ts "audio settings, usage and tooltips") | 1 | A |
| ✅ | UIX-08 | Edit and Mix window switch | Single key <br>[coverage](../tests/e2e/coverage.spec.ts "one key goes between the Edit and Mix windows") | 3 | A |
| ✅ | UIX-09 | Tooltips with shortcuts | Can be turned off <br>[workspace](../tests/e2e/workspace.spec.ts "audio settings, usage and tooltips") | 1 | A |
| 🟡 | UIX-10 | Keyboard and screen reader access | All core actions <br>_Controls are named and the shell works by keyboard. Editing the timeline with a screen reader isn't solved_ | 14 | A |
| ✅ | UIX-11 | Touch and pen | Tablets use the full layout, phones have their own <br>[touch](../tests/e2e/touch.spec.ts "timeline: a finger edits, two fingers scroll and pinch without editing, holding opens the menu") | 14 | B |
| ✅ | UIX-12 | Installable and offline | After first load <br>[offline](../tests/e2e/offline.spec.ts "installs, then opens and plays with no connection") | 14 | A |
| ✅ | UIX-13 | Demo session, tutorial and manual | With searchable help <br>[workspace](../tests/e2e/workspace.spec.ts "demo session, manual, shortcut sheet and notes") | 14 | A |
| ☐ | UIX-14 | Translations | Text kept separate from the start | 14 | B |
