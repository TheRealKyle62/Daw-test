# Plugin windows

Every built-in plugin should show what it is doing, let you grab it, and read as one product.

## Rules

1. The top of the window is a graph of the thing the plugin changes (response, echo times, transfer curve, stereo field), with real audio in it wherever that helps. Use `Graph` from `features/effects/kit.tsx`. The knobs come after, in titled sections (`Sec` in `Secs`).
2. If a setting has a place on the graph, it can be dragged there with a `Handle`. That gives mouse, touch, wheel and keyboard for free. Everything draggable also has a normal control, for screen readers and exact values.
3. A graph never lies. Draw from the same maths as the C++, or from data the engine sends (`useViz`, `useTap`). If it is a sketch of the setting and not a measurement, the caption says so.
4. Every parameter stays reachable. Hide a control only when another setting makes it do nothing (sync on hides the ms time), and keep the parameter list, order, ranges and ids unchanged: saved sessions and automation refer to them by number. New parameters go at the end, with a default that leaves old sessions sounding the same.
5. Names are never cut off with "…". Shorten the label with `[name, label]` when the section title already says the rest. On/Off is a switch, up to about six short choices are `Seg`, longer lists stay menus.
6. Works 320 px wide and by touch, in both themes, with `prefers-reduced-motion` (no movement that isn't data).
7. Colours: `cssVar()` for the interface, `COL` for bands and voices. Nothing else.
8. Drawing runs every frame: no allocation of large arrays per frame, no React state per frame. Two windows open together must stay under 4 ms of drawing a frame.

## Data

- `useTap(id)`: levels, spectra and waveform before and after any plugin. Measured only while its window is open.
- `useViz(id)`: the plugin's own `viz()` floats from C++ (about 30 times a second).
