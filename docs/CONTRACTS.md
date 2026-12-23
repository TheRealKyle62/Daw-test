# Contributor contracts

Rules that let separate parts be built at the same time and still fit together.

## Feature modules

- A feature lives in `src/features/NAME/`. Its `index.ts(x)` is loaded automatically. No shared file needs editing to add one.
- Register through: `registerCommand` (model/commands), `registerPanel` / `registerSlot` / `clipMenu` / `trackMenu` (ui/registry), `registerFx` (fx/registry).
- Every user action is a command with an id, a title and a menu, so it appears in search. Menus: File, Edit, View, Track, Clip, Event, Process, Options, Setup, Window, Help.
- Session changes go through `edit(label, fn, key?)`. That is what makes them undoable. Repeating `key` during a drag makes one undo step. Per-user state goes in `setUI`.
- Session times are whole samples. Notes are ticks (960 per quarter) from clip start. Convert only with `model/time.ts`.
- Feature data without a home in `types.ts` goes in `session.ext.NAME`, `track.ext`, `clip.ext` or `insert.ext`.
- Audio is raw float32 at the session rate, made with `addMedia()`, read with `readPCM()`. Media files are never modified; processing makes new media.
- Heavy work runs in a Web Worker. Engine-side code must not allocate per block.

## Audio

- `audio/engine.ts`: `startAudio play stop toggle locate playhead isPlaying onEngine liveParam liveNote setFxData watchFx meterOf renderOffline`. `playhead()` is already corrected for output latency, so video and cursors use it as is.
- `liveParam(track, key, v)` for drags, then `edit()` on release. Keys: `vol pan panR mute trim send.N.level send.N.pan send.N.mute fx.INSERTID.PARAMINDEX`.
- `renderOffline({start,end,taps,session})` runs the real mixer. Pass an altered session copy to render something different.

## Effects (C++)

- Subclass `Fx` in `engine/fx/NAME.h`; add it to `engine/registry_fx.h` (types 10-99) or `engine/registry_inst.h` (100-149); describe it in TypeScript with the same type number and parameter order.
- `process` is in place with n from 1 to 128, any size. No allocation in it. `param` may be called every block during automation, so it must be cheap and click-free (use `Smooth`).
- Report real latency from `latency()`. No standard library: maths is in `fmath.h`, memory is `arr<T>(n)` / `xfree`.
- Rebuild with `npm run engine` and commit `src/wasm/engine.wasm`.

## Interface

- Use the variables and classes in `ui/theme.css` and the shared controls in `ui/controls`. Both themes must work. No new fonts or colours outside track colours.
- Plain words, sentence case, no jargon that Pro Tools users wouldn't know. Every control has a name for screen readers. No control that does nothing.

## Tests

- Engine and model: `tests/unit/*.test.ts` in Node. Interface: `tests/e2e/*.spec.ts` in real Chrome through `window.daw`.
- A roadmap box is ticked only when the feature works and a test covers it.
