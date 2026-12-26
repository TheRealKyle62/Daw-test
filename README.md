# Browser DAW

A Pro Tools-style audio workstation that runs in the browser, with frame-accurate video.

Record, edit, mix, automate, work to picture, play instruments, process audio and bounce. The app has no server: sessions, audio and video stay in your browser's storage or a folder you choose. Plugins you add from other websites are the one exception, because they run their own code.

## Run it

Needs [Node.js](https://nodejs.org) 22 or later, and Chrome or Edge.

```sh
git clone https://github.com/TheRealKyle62/Daw-test.git
cd Daw-test
npm install
npm run dev
```

Open the address it prints and choose **Open demo session**. Help is under **Help > Manual**, and Ctrl+K finds commands and panels by name.

GitHub Pages can't host it, because the audio engine needs security headers that Pages doesn't send. Vercel works with the included `vercel.json`.

## Commands

| Command | What it does |
|---|---|
| `npm run dev` | Run it locally |
| `npm run build` | Make the production version |
| `npm test` | Engine and logic tests |
| `npm run e2e` | Tests in real Chrome |
| `npm run engine` | Rebuild the C++ engine (needs Clang) |

Set `CHROME` to your Chrome path if the browser tests can't find it.

## Tests

Every ✅ in the [feature list](docs/FEATURES.md) links to the test behind it, and `python3 scripts/status.py --check` fails if one is missing. GitHub Actions builds the C++ engine from source, then runs the unit tests and the tests in Chrome.

Not covered by any test: how it sounds to a person, real audio interfaces, real MIDI and control hardware, Safari on a real Mac or iPhone, and Firefox.

## More

- [Roadmap and progress](ROADMAP.md)
- [Every feature and its status](docs/FEATURES.md)
- [How it works](docs/ARCHITECTURE.md)
- [Rules for adding to it](docs/CONTRACTS.md)
- [Third-party code and licences](THIRD-PARTY.md)

## Licence

[MIT](LICENSE): use it, change it and share it, as long as the licence notice stays with it. Code from other people keeps its own terms, listed in [THIRD-PARTY.md](THIRD-PARTY.md).

## Visits

The live site tells its owner, in Discord, the rough location of each visit (city, region and country, worked out by Vercel from the IP address). The address itself isn't sent, stored or logged, and no cookies are used. Audio and sessions never leave the browser. See `api/visit.ts`. It does nothing in a copy of this project unless `VISIT_WEBHOOK` is set on Vercel.
