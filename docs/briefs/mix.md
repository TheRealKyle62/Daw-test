# Mixer, transport, tracks, automation writing, settings
You own `src/core/{mix,tracks,autowrite,markers}*`, `src/ui/{mix,transport,tracks,settings,palette,markers}*`, `src/engine/engine.{h,cpp}` for this round, `tests/mix_*`. Codes: TRN-01 to TRN-09 and TRN-12 to TRN-15, all TRK except TRK-08, REC-15, all MIX, AUT-01 to AUT-03, AUT-09 to AUT-12, AUT-14, MID-17 to MID-19, MID-21, UIX-01, UIX-03 to UIX-10.

- Engine changes keep every existing test passing and normal playback bit for bit. Measure the 128-track test before and after, tune the scheduler, report numbers. Shuttle and reverse need engine work.
- Panel "Transport" docked `top` and "Mix" docked `bottom`, both open by default. Record button runs `record.toggle` when that command exists. Smooth with 200 strips.
- Insert menus come from `ProcRegistry`. To open an effect set `app.settings["fxTarget"]` to the insert id and run `fx.open`. Moving or copying inserts and sends carries their automation.
- Click, monitor level, dim, mono, cue and listen modes never reach a bounce.
- Freeze and commit must null against the live mix below -120 dB.
- Settings: devices, buffer, exclusive mode, themes, interface scale, shortcut editor with conflicts, window layouts. Plain error messages with what to try. Session and device sample rates must agree or the user is told.
