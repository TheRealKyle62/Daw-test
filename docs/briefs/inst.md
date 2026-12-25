# Creative effects and instruments
You own `src/dsp/fx_*`, `src/inst/*`, `src/ui/inst*`, `tests/fx_*`, `tests/inst_*`. Codes: FX-15 to FX-28, MID-10, MID-13, INS-01 to INS-09. Someone else is writing `src/dsp/common` and the effect window; keep your own helpers in `src/dsp/fx_util.h`, namespace `daw::fxu`.

- Effects, exactly: `reverb convolve delay tape shimmer drive crush chorus flanger phaser tremolo autopan ringmod freqshift pitch vocoder grains doppler`. Impulse maker from a sweep as a plain function.
- Instruments: `synth.sub synth.fm synth.wave synth.grain keys.ep keys.organ drums sampler`, plus SFZ import with a report of ignored opcodes. MPE where it fits. MIDI effects (`Kind::MidiEffect`, rewriting `Block.midi`): `midi.arp midi.chord midi.scale midi.human midi.repeat`, releasing every note on stop, locate and loop.
- Samples load off the audio thread and swap in safely. Path hook in `src/inst/samples.h`.
- Sound designers will use this: dense reverbs with no metallic ring, synths clean of aliasing and clicks, pitch shift usable on speech. Prove with measurements and look at spectrograms of rendered examples as images. Table of speed as a multiple of real time, 16 voices. Process voices in AVX2 groups where it helps.
- Presets as data behind `std::vector<Preset> presetsFor(type)` (name, tags, params, state) in `src/dsp/presets.h`: at least 6 each, 30 for `synth.sub`.
- Screens: sampler zones and slicing, drum pads, wavetable, envelopes, mod matrix, preset browser, on-screen keyboard panel that also plays from the computer keyboard through `app.engine->midi`.
