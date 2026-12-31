# PianoForge in a browser

The modal engine and its room, compiled to WebAssembly, played from a page: an 88-key keyboard (mouse, computer
keyboard, Web MIDI), the pedals, the room, the engine's options, and a MIDI file player (the lab's own sequence player,
to the sample in the audio worklet; open or drop a .mid file, Ctrl+Space to play). With them, from the application:

- the sound presets (the application's ten, and one's own), the voicing of the hammers, the attack, the touch, the
  dampers, the lid, the output tone, the historical temperaments;
- a convolution reverb, with an impulse response of one's own (kept in the browser; 12 s at most);
- recording (R; 24-bit WAV, with its MIDI), the last take (Ctrl+S: what was played since the last ten seconds of
  silence, nothing to press before), and the open MIDI file exported as sound, faster than it plays;
- the piano gestures: keys of the MIDI keyboard that record, save the take or play the file;
- the piano in 3D ("Show the piano in 3D"): the notes of the file fall on it, those one plays rise from it, in the eighteen moods as
  they are made, with no hands, hands of glass or hands of skin, and what a hand does while it has nothing to play (it waits at its side,
  or leaves); on the whole screen too.

Recordings, takes and exports stay in the page, listed until it closes: each is saved by its button. A minute of
sound takes about 16 MB of memory. The autopilot is the application's only.

## Files

- `src/exports.cpp`: the engine's C interface (`pf_*`), a standalone module with no Emscripten JavaScript, built twice:
  `pianoforge.wasm`, and `pianoforge-relaxed.wasm` with fused multiply-adds (WebAssembly's relaxed SIMD). The page
  takes the second where the browser accepts it, the first elsewhere.
- `instrument.mjs`: writes `site/instrument.json` at the build, from the engine's own tables
  (`engine/include/pianoforge/instrument.hpp`): the rooms, the positions, the temperaments and the presets are the
  application's and the plugin's, not a copy.
- `site/`: the page (`index.html`, `app.js`, `style.css`).
  - `host.js`: the module and its memory, a command per setting; the audio worklet (`worklet.js`) and the exports'
    worker (`render-worker.js`) both play through it, so an export sounds as what is heard.
  - `share.jpg`: the picture shown where the page's address is shared (the repository's too: Settings > Social preview, by hand).
  - `sound.js`: the settings' sliders, the presets and the gestures, as the page's controls and as commands.
  - `recording.js` (what is heard, gathered on the audio thread), `take.js` (what was played; the MIDI and WAV files).
  - `stage.js`: the piano in 3D as the page has it, a canvas given to `stage-worker.js`, which draws on it, away from the page
    and from the sound; `stage-planner.js` reckons the hands of a piece meanwhile,
    and `stage-clock.js` says what is heard at an instant. See below.
  - The build copies the modules and the MIDI library (`media/midi`, as `site/midi/`) next to them.
- `stage/exports.cpp`: the 3D piano's C interface (`pfs_*`), the application's own scene and drawing (`stage/`) as
  `stage-module.js` and `.wasm`.
- `tests/page.test.mjs`: the page's logic and both modules, under Node, without a browser or a profile (in ctest).
- `check.mjs`: runs both modules under Node as the worklet does: imports, the real profile, the same sound as the
  native engine (level per window), the cost (dry, with the room, on headphones, with a convolution reverb).

Online: <https://wasabules.github.io/PianoForge/>, published by `.github/workflows/pages.yml` (the module built and
its tests run, then `site/` as it is) at every push to main that changes `web/` or the engine, or by hand.

The page leads in three steps: choose a piano (the bar's Piano chip and the first step open the pianos: a list,
each one's card with its credit, licence and sources, Load), start the engine (Start is there once a piano is), play.
The MIDI gallery (the player's Gallery..., or the third step) lists the library's pieces by composer with a search;
each one's card gives the composer's dates, the length, the notes, how long the pedal is down, the range, and the
file's author, source and licence, with Play (which starts the engine first when it is not running) and Open.

The page offers the pianos published with the releases (a `<name>.modal-profile.bin` asset with its
`<name>.modal-profile.json`: name, piano, credit, licence, source). A page cannot download a release asset from GitHub
(no CORS header), so the deployment copies them next to it and lists them in `profiles.json` with their size and
SHA-256; the page checks the SHA-256, keeps the profile in the browser (IndexedDB) and shows its credit. A visitor may
also choose their own `modal-profile.bin` (written by `forge export`), kept the same way, never uploaded. Only a
profile from a free bank is ever published (never one calibrated on a commercial library).

## The piano in 3D

`stage/` compiled for WebGL 2: its sixty shaders are the application's to the letter, and what a browser has not (reading a
picture of several points a pixel, for one) is answered in `stage/src/gl_web.cpp` and `renderer_web.cpp`. There are no threads (they ask
for headers that GitHub Pages does not send), so that what the application does aside is another worker's. The audio worklet
tells the drawing which frame it made when, on a port of its own; the picture shown is that of what is heard then. A worklet is late
to say so when the machine is loaded (the picture fell up to 0.2 s behind the sound): the page gives the browser's own word four times
a second (`getOutputTimestamp`; not in Firefox, where the question may wait on the audio thread), the worklet's serving until then. Measured in Chrome against
that clock: within 8 ms, and 5 ms with every core busy.

What does not load (the network cut, the graphics card's context lost) is tried again by itself after 1, 3, 8 and 20 s, and as soon
as the browser is on line again; then a button does.

0.75 MB, asked for at the button only. Then the graphics card's compiler: 4 to 6 s before the first picture on a GTX 1660 Ti, about 10 on
a UHD 630, a little less at the next visit (3.8 s for 5.2). Measured in Chrome on Linux at 1280 x 720, the comet and hands of skin:

| | GTX 1660 Ti | UHD 630 (integrated) |
|---|---|---|
| a picture | 3.9 ms, 60 a second | 65 to 74 ms, 13 a second |
| what the page then gives up | nothing | skin of a quarter of the triangles, then a smaller picture: 30 to 40 a second at 640 x 360 |

The page gives it up by itself, two seconds at a time, and stops where it no longer helps (`STEPS` in `stage-worker.js`). Firefox draws
it too; Safari, Windows and phones were not tried. Not there: moods of one's own, their pictures and places, the lamps, the videos.

## Build

Emscripten (emsdk, for instance in `~/emsdk`), CMake and Ninja:

```
source ~/emsdk/emsdk_env.sh
emcmake cmake -S . -B build/wasm -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/wasm          # also copies the modules into web/site/ and writes instrument.json there
ctest --test-dir build/wasm       # the engine's tests and the page's, run by Node
node web/check.mjs                # the modules against the native engine (needs the native build and a profile)
```

## Play

A local server (the audio worklet and Web MIDI need `localhost` or HTTPS):

```
python -m http.server 8080 --bind 127.0.0.1 --directory web/site
```

then <http://localhost:8080>: choose `corpus/reference/noire-dry/modal-profile.bin` once, then Start.

Measured (Node 22, 48 kHz, render quanta of 128): the profile parses in about 0.1 s; 64 voices with the pedal down
and the sympathetic strings, blocks of 128, take 18 % of the audio thread with the relaxed module and 21 % with the plain
one (29 % before the two; a laptop's Core i7-9750H), 1 to 2 % more with the room, about 5 % more with a 3 s
convolution reverb. An export runs at about twelve times the playing speed. The output latency is the browser's and the system's (10 to 40 ms), not ASIO's. Web MIDI: Chrome, Edge, Firefox; not Safari. The page
asks for it only on "Connect a MIDI keyboard" (Firefox's question is a dialog over the page, installing a permission
add-on for the site; asked at Start, it held the page still); once allowed, the keyboards connect by themselves.
