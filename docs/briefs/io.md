# Sessions, import, export and exchange
You own `src/io/*`, `src/offline/loudness*`, `src/ui/files*`, `src/ui/browser*`, `src/ui/bounce*`, `src/ui/demo*`, `tests/io_*`. Codes: all SES, all EXP, MID-09 file side, COL-04, UIX-13 demo session.

- First hour: commit a simple `help.demo`: about a minute of pleasant original music made in code, several tracks, a bus, sends, fades, automation, markers, MIDI clips. Improve it later. Instrument types will be `synth.sub`, `drums`, `sampler`; include generated audio so it is never silent without them.
- A session is a folder: `session.json`, `Audio`, `Backups`, `Rendered`. Saves go to a new file, are flushed, then replace the old one. A damaged file opens the newest good backup and says so. Fill `app.pool` on load. Home panel, recent list, autosave, relink, archive to one file, templates.
- Import converts once to a 32-bit float WAV at the session rate (`writeFloatWav`, then `mapPcm`) on `app.job`. Write a windowed-sinc rate converter with AVX2, stopband under -120 dB, same result for any block size. Media Foundation covers AAC, M4A and WMA. Keep BWF time, iXML, loop points and markers.
- Export several formats from one pass, tails, dither, naming tokens, metadata, stems, queue. FLAC must decode bit for bit. MP3 only with a permissive encoder. BS.1770-4 loudness in `src/offline/loudness.{h,cpp}` as a clean API others will use; commit it early.
- MIDI files, EDL, DAWproject, marker text, session report. AAF last: leave it out and say so if it does not reach real quality.
- Every reader faces hostile files. Bounds-check all of it and test with truncated and randomly damaged input.
