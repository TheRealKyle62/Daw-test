# MIDI editing, devices and composing
You own `src/core/midi*`, `src/ui/{midi,notation,launcher}*`, `src/app/midi_*`, `tests/midi_*`. Codes: MID-01 to MID-08, MID-09 recording side, MID-11, MID-12, MID-14 to MID-16, MID-20, TRK-06, REC-17 for MIDI, PLG-07, INS-10. MIDI files, arpeggiator-type effects and computer keyboard playing belong to others.

- Panel "Piano roll" docked `bottom`: several clips with ghost notes, controller lanes with curves, scale lock, audition. Exact on looped and trimmed clips. Smooth with 50,000 notes.
- Quantise with grooves, plus transpose, legato, strum, humanise and the rest as plain functions; the recorder will call input quantise.
- Drum editor, step sequencer, event list, notation with proper layout and PDF printing.
- Devices through winmm or WinRT: several at once, hot plugging, time-stamped input turned into sample positions, thru, external output released on stop, clock and MTC out, MIDI learn saved with the session, Mackie Control tested against a simulated device.
- MIDI recording with merge, replace, loop takes and retrospective capture. Create command `record.toggle` with a list of callbacks in `src/app/midi_record.h`; the audio recorder joins it later.
- Clip launcher needs a little engine support: agree nothing silently, keep it tiny, and describe it in your report. The mixer person owns `engine.{h,cpp}` this round.
- Prove timing to the sample, tempo ramps and loops included.
