# Feature checklist

What the program has to cover. Browser-only wording means the closest native Windows equivalent. C items are optional.
## 1. Sessions and files
### Sessions
- **SES-01 New session** Name, sample rate, bit depth, frame rate, start timecode, location
- **SES-02 Sample rates** 44.1, 48, 88.2 and 96 kHz
- **SES-03 High sample rates** 176.4 and 192 kHz where the device allows
- **SES-04 Bit depths** 16-bit, 24-bit and 32-bit float files
- **SES-05 Save, Save As, Save Copy In** Copy can include or exclude audio
- **SES-06 Autosave and crash recovery** Continuous edit log plus timed backups
- **SES-07 Reopen recent** List with last-opened date
- **SES-08 Session templates** Music, post, podcast, sound design, blank
- **SES-09 Archive and restore** Single file with all media
- **SES-10 Import session data** Bring chosen tracks, routing or plugins from another session
- **SES-11 Revert to backup** Browse saves by time
- **SES-12 Session notes** Free text and per-track comments
### Media
- **SES-13 Import audio** WAV, AIFF, FLAC, MP3, AAC, Ogg
- **SES-14 Drag and drop** To the timeline, a track, or the clip list
- **SES-15 Sample rate conversion** High quality, on import
- **SES-16 Broadcast WAV timestamps** Read and write the original position
- **SES-17 iXML and field recorder metadata** Scene, take, channel names
- **SES-18 Clip list** Search, sort, rename, find on timeline
- **SES-19 Media browser** Preview folders in time with the session, tags, favourites
- **SES-20 Batch rename** Find, replace, number, prefix
- **SES-21 Relink missing files** Search by name, length and content
- **SES-22 Remove unused** Lists what goes before deleting
- **SES-23 Storage meter** Space used and left, with warnings
- **SES-24 Save to real folder** Chrome and Edge
## 2. Transport and navigation
### Transport
- **TRN-01 Play, stop, return to zero** Spacebar control
- **TRN-02 Fast forward and rewind** Buttons and keys
- **TRN-03 Loop playback** Seamless at any length
- **TRN-04 Pre-roll and post-roll** Set by time or bars
- **TRN-05 Insertion follows playback** On or off
- **TRN-06 Dynamic transport** Play range separate from edit selection
- **TRN-07 Half-speed and variable-speed playback** Forward and reverse shuttle
- **TRN-08 Numeric keypad transport** Pro Tools-style
### Counters, rulers and locations
- **TRN-09 Main and sub counters** Bars and beats, min:sec, timecode, samples, feet and frames
- **TRN-10 Rulers** Show or hide each time format
- **TRN-11 Type to locate** Enter a position in any format
- **TRN-12 Markers** Named, coloured, numbered
- **TRN-13 Memory locations** Store selection, zoom, track visibility and groups
- **TRN-14 Track markers** Markers belonging to one track
- **TRN-15 Marker lists** Import and export as text
- **TRN-16 Zoom** Horizontal, vertical, waveform, to selection, to fit
- **TRN-17 Zoom presets and toggle** Five slots and a toggle
- **TRN-18 Scrolling modes** None, page, continuous
- **TRN-19 Universe view** Whole-session overview
- **TRN-20 Track pin** Keep chosen tracks at the top of the window
## 3. Tracks
### Types
- **TRK-01 Audio track** Mono and stereo, multichannel in Phase 9
- **TRK-02 Aux input** Effects returns and submixes
- **TRK-03 Master fader** Controls an output or bus
- **TRK-04 VCA master** Controls a group without passing audio
- **TRK-05 Basic and routing folders** Nested
- **TRK-06 MIDI track** Sends to an instrument or device
- **TRK-07 Instrument track** MIDI and audio in one
- **TRK-08 Video track** See section VID
### Management
- **TRK-09 Create, duplicate, delete, reorder** Including several at once
- **TRK-10 Name and colour** Palette plus custom
- **TRK-11 Mute and solo** Solo in place, solo safe, exclusive solo
- **TRK-12 Listen modes** After-fader and pre-fader listen
- **TRK-13 Track height** Micro to fit-to-window
- **TRK-14 Show and hide** Track list with search and filters
- **TRK-15 Make inactive** Frees processing and keeps settings
- **TRK-16 Freeze** Temporary render
- **TRK-17 Commit** Permanent render to a new track
- **TRK-18 Track presets** Save the whole channel
- **TRK-19 Sample or tick timebase** Per track
## 4. Editing
### Modes and tools
- **EDT-01 Slip mode** Free movement
- **EDT-02 Grid mode** Absolute and relative
- **EDT-03 Shuffle mode** Clips close up and push along
- **EDT-04 Spot mode** Place by typed position or original timestamp
- **EDT-05 Zoomer tool** Click and drag
- **EDT-06 Trim tool** Standard, time stretch and loop
- **EDT-07 Selector tool** With linked track selection
- **EDT-08 Grabber tool** Time, separation and object
- **EDT-09 Smart Tool** Trim, select, grab and fade by cursor position
- **EDT-10 Pencil tool** Draw automation and repair waveforms
- **EDT-11 Scrub tool** Audible scrub with picture
### Clip editing
- **EDT-12 Cut, copy, paste, duplicate, repeat** Including special paste for automation
- **EDT-13 Separate and heal** At selection, grid or transients
- **EDT-14 Trim to selection or insertion** Start and end
- **EDT-15 Nudge** Set value in any time format
- **EDT-16 Slip contents** Move audio inside a fixed clip
- **EDT-17 Sync points** Align by a point inside the clip
- **EDT-18 Snap to start, sync point or end** Relative to playhead or another clip
- **EDT-19 Mute and lock clips** Edit lock and time lock
- **EDT-20 Clip groups** Nested, with ungroup and regroup
- **EDT-21 Clip looping** Trim to any repeat count
- **EDT-22 Consolidate** Render to one file
- **EDT-23 Reverse, invert, normalise, DC removal** Rendered, original kept
- **EDT-24 Tab to Transient** Forward, back and select between
- **EDT-25 Strip Silence** Threshold, padding and preview
- **EDT-26 Insert silence and cut time** All tracks, including tempo and markers
- **EDT-27 Edit and mix groups** Shared or separate, quick suspend
- **EDT-28 Undo history** Named list, jump to any step
- **EDT-29 Replace clip** Swap all matching clips
- **EDT-30 Clip effects** Gain, EQ and dynamics saved on the clip
### Fades and gain
- **EDT-31 Fade in, out and crossfade** Equal power, equal gain, S-curve, custom
- **EDT-32 Batch fades** Across many clips
- **EDT-33 Automatic edge fades** Click prevention
- **EDT-34 Clip gain** Static and line, follows the clip
- **EDT-35 Convert clip gain and volume automation** Both directions
### Playlists and comping
- **EDT-36 Alternate playlists** Unlimited per track
- **EDT-37 Playlist view** Audition and promote by selection
- **EDT-38 Take ratings** Filter by rating
- **EDT-39 Quick swipe comping** Drag across takes with automatic crossfades
- **EDT-40 Target playlists** Send chosen parts to a named comp
## 5. Recording
### Input
- **REC-01 Device and channel selection** Per track
- **REC-02 Input capability check** Shows real channel count, rate and processing state
- **REC-03 Record arm and input monitoring** Auto and input-only
- **REC-04 Voice processing off** Requested and verified
- **REC-05 Input meters and clip hold** Before recording starts
- **REC-06 Latency calibration** Loopback measurement per device
- **REC-07 Manual record offset** In samples or ms
- **REC-08 More than two inputs** If the browser and device expose them
### Modes
- **REC-09 Standard record** New file per pass
- **REC-10 Punch in and out** By selection, with pre-roll
- **REC-11 QuickPunch** Punch on the fly during playback
- **REC-12 Loop record** Each pass becomes a take
- **REC-13 TrackPunch** Arm and punch individual tracks
- **REC-14 Destructive record** Explicit opt-in with a warning
- **REC-15 Click and count-in** Own sounds and routing
- **REC-16 Disk-safe recording** At most one second lost in a crash
- **REC-17 Retrospective record** Capture recent MIDI already played. Audio while armed
- **REC-18 Bus recording** Print any bus to a track
- **REC-19 Talkback and listenback** With dim
## 6. Mixing and routing
### Mix window
- **MIX-01 Channel strips** Narrow and wide
- **MIX-02 Volume fader** -inf to +12 dB, fine adjust, type a value
- **MIX-03 Pan** Stereo dual pan, selectable pan law
- **MIX-04 Ten inserts per track** Drag to move, copy or reorder
- **MIX-05 Ten sends per track** Pre or post fader, with pan and mute
- **MIX-06 Sends on faders** Mix a cue across all tracks
- **MIX-07 Meters** Peak, RMS, VU, K-scales, with hold and clip
- **MIX-08 Gain reduction meters** On each channel
- **MIX-09 Mixer snapshots** Store and compare
- **MIX-10 Copy channel settings** All or chosen parts
- **MIX-11 Spill** Show only the members of a VCA or folder
### Routing
- **MIX-12 Buses** Internal and output, named
- **MIX-13 I/O setup** Inputs, outputs and buses, with saved layouts
- **MIX-14 Sidechain** From any bus or track
- **MIX-15 Multiple outputs per track** Main plus extra destinations
- **MIX-16 Automatic delay compensation** All paths, with a readout per track
- **MIX-17 Manual delay adjustment** Per track
- **MIX-18 Feedback detection** Prevents and explains loops
- **MIX-19 Control room** Monitor level, dim, mono, mute, alternate speakers
- **MIX-20 Cue mixes** Separate headphone balances where outputs allow
## 7. Automation
- **AUT-01 Automate everything** Volume, pan, mute, sends and plugin parameters
- **AUT-02 Off, Read, Touch, Latch, Write** Per track
- **AUT-03 Touch/Latch and Trim modes** Trim offsets existing moves
- **AUT-04 Automation lanes** Several visible per track
- **AUT-05 Breakpoint editing** Add, drag, thin, cut, copy, paste
- **AUT-06 Curves** Linear, exponential, S-curve and steps
- **AUT-07 Drawing shapes** Free, line, triangle, square, random
- **AUT-08 Follows edits** Moves with clips, or stays put
- **AUT-09 Write to start, end, all or selection** Manual write commands
- **AUT-10 Preview and capture** Try a setting before writing
- **AUT-11 AutoMatch time** Glide back to earlier values
- **AUT-12 Suspend by type** Whole session or one track
- **AUT-13 Thinning** Adjustable amount
- **AUT-14 Automation modulators** LFO and envelope follower
## 8. Video
### Playback
- **VID-01 Import video** MP4, MOV and WebM
- **VID-02 Codec check on import** Says plainly what will and won't play
- **VID-03 Frame-accurate playback** Locked to the audio clock
- **VID-04 Frame-accurate scrub and jog** Single-frame steps
- **VID-05 Play during loop, record and edit** No audio interruption
- **VID-06 Quality setting** Full, half, quarter. Frames drop before audio
- **VID-07 Sync offset** Frames or ms, saved per display
- **VID-08 Proxy files** Lighter version for heavy sources
- **VID-09 ProRes** Add-on decoder
### Window and timeline
- **VID-10 Video window** Dock, float, resize, fit
- **VID-11 Second monitor and full screen** Remembers its place
- **VID-12 Video track with thumbnails** Frame or block view
- **VID-13 Extract audio from video** All tracks, in sync
- **VID-14 Move, trim and spot video** To a timecode or frame
- **VID-15 Several clips and video tracks** Switch between cuts
- **VID-16 Timecode rates** 23.976, 24, 25, 29.97 and 30 with drop-frame, 50, 59.94, 60
- **VID-17 Timecode ruler and session start** Offset, usually 01:00:00:00
- **VID-18 Timecode overlay** Position, size and opacity
- **VID-19 Feet and frames** 35 mm
- **VID-20 Frame rate mismatch warning** With pull-up and pull-down options
- **VID-21 Scene cut detection** Markers at picture cuts
- **VID-22 Compare two cuts** Side by side or wipe
### Export
- **VID-23 Export video with new mix** Copies the picture untouched when possible
- **VID-24 Re-encode with overlays** H.264, burnt-in timecode
- **VID-25 Multiple audio tracks** Where the container allows
## 9. Built-in effects
### Dynamics
- **FX-01 Compressor** Peak or RMS, knee, lookahead, mix, sidechain filter
- **FX-02 Limiter** True peak, lookahead
- **FX-03 Gate and expander** Hold, range, hysteresis
- **FX-04 De-esser** Wideband and split
- **FX-05 Multiband compressor** Four bands
- **FX-06 Bus compressor** Stepped controls, own design
- **FX-07 Transient shaper** Attack and sustain
- **FX-08 Dynamic EQ** Per-band threshold
### EQ and filters
- **FX-09 Parametric EQ** Eight bands with live spectrum
- **FX-10 High and low-pass filters** 6 to 48 dB per octave
- **FX-11 Linear phase EQ** Latency reported
- **FX-12 Creative filter** Envelope and LFO
- **FX-13 EQ match** From a reference
- **FX-14 Telephone, radio and speaker effects** Worldising for post
### Space and time
- **FX-15 Algorithmic reverb** Room, hall, plate, chamber
- **FX-16 Convolution reverb** Load your own impulse responses
- **FX-17 Delay** Sync, ping-pong, filter, feedback
- **FX-18 Tape and multi-tap delay** Modulation and saturation
- **FX-19 Shimmer and freeze** Ambient and drone design
- **FX-20 Impulse response maker** From a recorded sweep
### Colour, modulation and pitch
- **FX-21 Saturation and distortion** Several curves, oversampled
- **FX-22 Bitcrusher** Bit depth and rate
- **FX-23 Chorus, flanger, phaser** Tempo sync
- **FX-24 Tremolo, auto-pan, ring mod, frequency shifter** Audio-rate where useful
- **FX-25 Pitch shifter** With formant control
- **FX-26 Vocoder** Internal or external carrier
- **FX-27 Granular processor** Texture design
- **FX-28 Doppler** Pass-by with path editor
### Utility and metering
- **FX-29 Trim** Gain, polarity, channel swap, mono
- **FX-30 Stereo width and mid/side** With mono bass option
- **FX-31 Signal generator** Sine, sweep, noise, pips
- **FX-32 Loudness meter** Integrated, short-term, momentary, range, true peak
- **FX-33 Spectrum and spectrogram** Adjustable resolution
- **FX-34 Phase and correlation** With goniometer
- **FX-35 Tuner** Guitar and vocal
- **FX-36 Reference player** Level-matched comparison
### Rendered processing
- **FX-37 Apply any effect to a clip** Preview, handles, whole file or selection
- **FX-38 Processing chains** Several effects at once
- **FX-39 Batch process** Many clips together
## 10. MIDI and composition
### Editing
- **MID-01 Piano roll** Draw, move, trim, velocity, multi-track view
- **MID-02 Controller lanes** CC, pitch bend, aftertouch
- **MID-03 Quantise** Grid, strength, swing, tuplets, groove
- **MID-04 Input quantise** While recording
- **MID-05 Transpose, velocity and duration tools** With scale lock
- **MID-06 Drum editor and step sequencer** Per-step probability and ratchet
- **MID-07 Event list** Exact values
- **MID-08 Notation view** View and print
- **MID-09 Merge, replace and loop recording** MIDI
- **MID-10 MIDI effects** Arpeggiator, chords, scale, humanise, note repeat
- **MID-11 MPE** Per-note expression
### Input and sync
- **MID-12 MIDI devices** Where the browser supports Web MIDI
- **MID-13 Computer keyboard as piano** With octave and velocity
- **MID-14 MIDI learn** Any parameter
- **MID-15 MIDI clock and MTC** Send. Receiving is experimental
- **MID-16 MIDI timing offset** Per device
### Tempo and structure
- **MID-17 Tempo map** Steps, ramps, tap tempo
- **MID-18 Metre map** Any time signature
- **MID-19 Identify beat** Build tempo from a recording
- **MID-20 Key and chord tracks** Guide editing and MIDI effects
- **MID-21 Arranger track** Reorder song sections
## 11. Instruments
- **INS-01 Subtractive synth** Oscillators, filters, envelopes, LFOs, mod matrix
- **INS-02 Sampler** Zones, velocity layers, loops, slicing
- **INS-03 Drum machine** Pads, choke groups, per-pad outputs
- **INS-04 FM synth** Six operators
- **INS-05 Wavetable synth** Import your own tables
- **INS-06 Granular synth** From any clip
- **INS-07 Electric piano and organ** Modelled
- **INS-08 SFZ import** Common features first
- **INS-09 Preset browser** Tags, favourites, search
- **INS-10 Clip launcher** Loop-based sketching
## 12. Post-production
### Dialogue and ADR
- **PST-01 ADR cue list** Character, line, in and out, status, notes
- **PST-02 Streamers, beeps and countdown** Drawn over picture
- **PST-03 ADR record modes** Rehearse, record, play back, with muted production sound
- **PST-04 Take management** Ratings and best take
- **PST-05 Cue sheet import and export** CSV and PDF
- **PST-06 Room tone fill** Build a longer bed from a selection
- **PST-07 Dialogue alignment** Match ADR timing to the original
- **PST-08 Transcription** Searchable, on-device if practical
### Foley and sound editing
- **PST-09 Foley cue list** Feet, moves and props by character
- **PST-10 Spotting list** Notes tied to timecode
- **PST-11 Field recorder workflow** Find matching channels by timecode
- **PST-12 Sound library search** Local metadata search and spot to timeline
- **PST-13 Conform** Move edits to match a new cut using EDL or AAF
- **PST-14 Change list from two videos** Suggested matches to approve
### Surround and delivery
- **PST-15 Surround formats** LCR, quad, 5.1, 7.1
- **PST-16 Immersive bed** 5.1.4 and 7.1.4
- **PST-17 Surround panner** Divergence, LFE, automation
- **PST-18 Downmix and fold-down** Editable coefficients
- **PST-19 Binaural monitoring** Generic head model, for monitoring only
- **PST-20 Ambisonics** First to third order, for VR and games
- **PST-21 Loudness targets** Editable EBU R128, ATSC A/85 and streaming presets
- **PST-22 Loudness report** Pass or fail with timecode of problems
- **PST-23 Stem setup** Dialogue, music, effects and M&E
- **PST-24 ADM BWF export** Research item. No claim of Dolby approval
## 13. Time, pitch and restoration
### Time and pitch
- **TPR-01 Time stretch** Rhythmic, polyphonic, solo, varispeed
- **TPR-02 Elastic audio** Warp markers and tempo following
- **TPR-03 Quantise audio** One track or phase-locked groups
- **TPR-04 Slice to clips or sampler** From transients
- **TPR-05 Vocal pitch editor** Notes, drift, vibrato, formant
- **TPR-06 Automatic pitch correction** Key, speed, humanise
- **TPR-07 Groove extraction** From audio or MIDI
- **TPR-08 Key and tempo detection** With confidence shown
### Restoration
- **TPR-09 Broadband noise reduction** Learned profile and adaptive
- **TPR-10 Hum removal** 50 and 60 Hz with harmonics
- **TPR-11 De-click and de-clip** With preview of what is removed
- **TPR-12 De-reverb** Speech first
- **TPR-13 Spectral editor** Paint, attenuate, repair
- **TPR-14 Stem separation** Only with a suitably licensed model that runs locally
## 14. Export and exchange
### Bounce
- **EXP-01 Bounce mix** Offline or real time, selection or session
- **EXP-02 Formats** WAV, AIFF, FLAC, MP3, AAC and Opus
- **EXP-03 Several formats at once** From one pass
- **EXP-04 Stems and buses** With or without master processing
- **EXP-05 Track bounce** Aligned to session start or timestamp
- **EXP-06 Dither** TPDF and noise-shaped
- **EXP-07 Loudness and peak normalising** With a report
- **EXP-08 Tails and handles** Automatic tail detection
- **EXP-09 Metadata and artwork** Tags, ISRC, broadcast data
- **EXP-10 Naming rules** Track, date, version, number
- **EXP-11 Bounce queue** Runs while you keep working
### Exchange
- **EXP-12 AAF import** Clips, fades, gain, handles, with a report of anything skipped
- **EXP-13 AAF export** Embedded or linked media
- **EXP-14 EDL import** For conform
- **EXP-15 MIDI file import and export** With tempo and markers
- **EXP-16 DAWproject** Open exchange format used by several DAWs
- **EXP-17 Session report as text** Tracks, clips, plugins, timecode
## 15. Plugins, control and scripting
- **PLG-01 Web Audio Modules host** Load, automate, save, compensate
- **PLG-02 Plugin manager** Approve, disable, search, favourites
- **PLG-03 Safe mode** Open a session with plugins off
- **PLG-04 Effect scripting** Write an effect in a code panel
- **PLG-05 Batch scripting** Run commands across a session
- **PLG-06 Macros** Record a chain of commands to one key
- **PLG-07 Mackie Control** Faders, transport, meters, banks
- **PLG-08 Remote control page** Phone or tablet on the same network
- **PLG-09 Native helper app** Possible route to better latency and real plugins. Separate project
## 16. Game audio
- **GAM-01 Region batch export** Hundreds of files from markers or clips
- **GAM-02 Naming templates** Prefix, category, number, variation
- **GAM-03 Variation maker** Random pitch, level, timing and layers from a saved seed
- **GAM-04 Seamless loop maker** Zero crossings, crossfade, loop points in the WAV
- **GAM-05 Random container preview** Audition variations as a game would
- **GAM-06 Layer crossfade preview** Drive layers from one parameter
- **GAM-07 Wwise import sheet** Tab-delimited
- **GAM-08 FMOD-ready folders** Organised by event
- **GAM-09 Asset loudness matching** By category
## 17. Collaboration (optional)
- **COL-01 Accounts and cloud sessions** Needs hosting budget
- **COL-02 Share link** View, comment or edit
- **COL-03 Timestamped comments** On audio and picture
- **COL-04 Version history** Compare and restore
- **COL-05 Live co-editing** With track locking
- **COL-06 Remote recording** Local capture, uploaded afterwards
## 18. Interface and settings
- **UIX-01 Command search** Run anything by name
- **UIX-02 Undo and redo** Everywhere
- **UIX-03 Shortcut presets and editor** Pro Tools-style, conflicts shown
- **UIX-04 Dark and light themes** With contrast and meter colour options
- **UIX-05 Window layouts** Save and recall
- **UIX-06 System usage** Audio load, dropouts, storage, latency
- **UIX-07 Audio settings** Output device where supported, buffer preference
- **UIX-08 Edit and Mix window switch** Single key
- **UIX-09 Tooltips with shortcuts** Can be turned off
- **UIX-10 Keyboard and screen reader access** All core actions
- **UIX-11 Touch and pen** Tablet editing, no phone editing
- **UIX-12 Installable and offline** After first load
- **UIX-13 Demo session, tutorial and manual** With searchable help
- **UIX-14 Translations** Text kept separate from the start
