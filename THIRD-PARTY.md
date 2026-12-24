# Third-party code

What this project uses from other people, and on what terms. The full licence texts go out with the site in [`public/licences/third-party.txt`](public/licences/third-party.txt), which Help, Licences opens. `node scripts/licences.mjs` rebuilds it from the installed packages.

## In the app

| Part | Version | Licence | Used for |
|---|---|---|---|
| [React](https://github.com/facebook/react), React DOM | 19 | MIT | Interface |
| [Immer](https://github.com/immerjs/immer) | 11 | MIT | Session edits and undo |
| [Mediabunny](https://github.com/Vanilagy/mediabunny) | 1.66 | MPL-2.0 | Reading and writing video and compressed audio |
| `@mediabunny/prores` | 1.66 | MPL-2.0 | ProRes decoding |
| `@mediabunny/flac-encoder` | 1.66 | MPL-2.0, with bundled codec licences | FLAC export |
| `@mediabunny/mp3-encoder` | 1.66 | MPL-2.0. Contains LAME, LGPL | MP3 export |
| `@mediabunny/aac-encoder` | 1.66 | MPL-2.0. Contains FFmpeg's AAC encoder, LGPL-2.1 | AAC export |
| [Barlow Semi Condensed](https://github.com/jpt/barlow) | 5.3 (Fontsource) | OFL-1.1 | Interface font |
| [Bravura](https://github.com/steinbergmedia/bravura) | Outlines only, in `src/features/midi/glyphs.ts` | OFL-1.1, in `public/licences/bravura.txt` | Music symbols |
| [Web Audio Modules SDK](https://www.npmjs.com/package/@webaudiomodules/sdk) | 0.0.12, in `public/vendor/wam-sdk.js` | MIT, by the WebAudioModules Working Group | Hosting web plugins |

### `public/vendor/wam-sdk.js`

This is `dist/index.js` from the npm package `@webaudiomodules/sdk` 0.0.12 with its last line, a source map link, removed. Nothing else is changed. `scripts/check-vendor.sh` downloads the package and compares the two.

It's kept as a file because plugins loaded from other addresses need to reach the same copy.

## Written for this project

The C++ engine, effects, instruments and offline processing in `/engine` use no outside libraries. `src/wasm/*.wasm` are built from them by `scripts/build-engine.sh` and `scripts/build-offline.sh`. The example plugin in `public/wam/tremolo` is also our own.

## Test files

Everything in `tests/fixtures` was made for this project and contains no one else's material.

| Files | How they were made |
|---|---|
| `*.mp4`, `*.webm`, `*.mov` | `tests/fixtures/make.py` draws flashes and beeps and encodes them with FFmpeg |
| `aaf/*.aaf.gz` | Written by script to match how Media Composer, Premiere Pro and Resolve lay out their files. They didn't come from those programs, so real exports may still differ |
| `aaf/check.py` | Reads our AAF files back with [pyaaf2](https://github.com/markreidvfx/pyaaf2), MIT. It's only used by tests and isn't shipped |

## Worth knowing before selling or distributing it

- LAME and FFmpeg are LGPL. They run as separate WebAssembly files inside their packages, and anyone who receives the app must be able to get their licence and source
- Some countries still have patents on parts of AAC and H.264. The browser provides H.264
- None of this is legal advice
