# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

PianoForge is a concert grand piano simulator: a real-time C++20 **modal engine** (banks of complex resonators)
plays a **modal profile** that an offline Python **forge** measures from a rendered reference corpus. One engine,
several shells: the JUCE standalone app, a VST3/AU plugin, an OBS Studio plugin, and a WebAssembly build.
`README.md` is the user manual (features, menus, shortcuts). `docs/building-a-profile.md` explains the
bank → profile method in depth.

## Commands

Windows is the daily platform (`windows-msvc` / `windows-release` presets, `.venv\Scripts\...`); the commands below
use the Linux presets (`linux-gcc` / `linux-release`) and macOS has `macos-clang` / `macos-release`. JUCE 9.0.5 is
fetched at configure time into `build/_deps`.

```
cmake --preset linux-gcc
cmake --build --preset linux-release                       # everything: engine, app, plugin, forge kernels, monitor
cmake --build --preset linux-release --target modal_engine_test   # one target
ctest --preset linux-release                               # all C++ tests
ctest --preset linux-release -R modal_engine               # one test (names: velocity_curve, mode_bank, modal_engine,
                                                           # room, sequence, upsampler, limiter, tone, piano_gestures,
                                                           # audio_feed, stream_look, stage_mood, application_moods, application_parts, application_overload, plugin_host, plugin_host_lv2, stage_scene, stage_hands, stage_flat, stage_program, stage_film (needs FFmpeg, else it skips),
                                                           # obs_overlay, obs_eye, obs_plugin)
xvfb-run -a ctest --preset linux-release                   # headless Linux: plugin_host needs a display
build/linux-gcc/app/PianoForgeApp_artefacts/Release/PianoForge
cmake --install build/linux-gcc --component pianoforge --prefix ~/.local   # Linux: app, menu entry, icons
(cd build/linux-gcc && cpack -G DEB)                     # .deb (or RPM): app + VST3 + LV2, cmake/packaging.cmake
```

Release builds use JUCE's LTO flags: with GCC the app's link alone takes several minutes, and a change to the app's
compile definitions recompiles every JUCE module. To iterate on the app, a second build folder without LTO links in
seconds: `cmake -S . -B build/linux-dev -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DFETCHCONTENT_BASE_DIR=$PWD/build/_deps
-DPIANOFORGE_PLUGIN=OFF`, then `cmake --build build/linux-dev --target PianoForgeApp`. Never start a second build in the same build folder while one runs
(ninja does not lock it). To try the GUI without touching the real settings, run it with `HOME` pointed at a scratch
folder (`XDG_CONFIG_HOME` alone does not do: settings already in `~/.config` are kept, see `app/src/SettingsLocation.h`).

C++ tests are plain executables (no framework): a local `check(cond, "what")` prints `[PASS]`/`[FAIL]` and the exit
code is the failure count. Engine tests use synthetic profiles built in the test; tests that need the corpus skip
when it is absent. Set `PIANOFORGE_NO_TIMING=1` on a loaded/shared machine so timing checks (room, upsampler) only
inform. On Linux and macOS the OBS feed and stream-look channels are POSIX shared memory, which outlives its
processes (`/dev/shm/PianoForgeFeed*`, by design: readers keep it across application restarts); tests that use it
`shm_unlink` their own names first. The plugin's sound tests find their profile through the application's settings
(its `corpus`), and compare the plugin with that profile; the path given to `PianoForgePluginTest` (ctest: Noire's)
is used only when the corpus has none.

App headless modes (see `app/src/Main.cpp`): `--selftest <corpus pass folder> <report>`,
`--render in.mid out.wav <corpus pass folder> [--engine modal]`, `--check-update <address> <report>`, `--list-audio`,
`--midi-monitor`, `--moods-check` (the moods' library alone: a ctest), `--parts-check` (what is installed with it, found: a ctest, and
how each package is tried), `--overload-check` (Linux: an audio thread that cannot keep up does not get the program killed, a ctest), `--ui-snapshots`, `--mirror-check`, `<piece.mid> --window-snapshot <file.png> [seconds] [--window-size
WxH] [--stage [--customise] | --flat] [--video out.mp4]` (the main window, or the 3D piano's, perhaps with the mood's editor open, or the 2D one's, or "Make a video" making that file as the settings say, with the piece playing silently: README's docs/images; run with a scratch HOME and
`PIANOFORGE_AUDIO_FEED` set so that the real settings and the OBS feed stay untouched).

Python tools (three editable packages, one venv at the repo root, Python ≥ 3.11):

```
python -m venv .venv
.venv/bin/pip install -e tools/bench -e tools/forge -e tools/profile pytest
.venv/bin/python -m pytest -q tools/forge/tests                       # CI runs the forge tests with pytest
.venv/bin/python -m pytest -q tools/forge/tests/test_modes.py -k name  # one test
.venv/bin/python -m unittest discover -s tools/bench/tests
.venv/bin/python -m unittest discover -s tools/profile/tests
python3 -m unittest discover -s improvisers/tests                     # the autopilot's engines (standard library only)
```

The forge's native kernels must be built for the native-vs-Python tests to run (otherwise they skip):
`cmake -S tools/forge/native -B build/forge-native -DCMAKE_BUILD_TYPE=Release && cmake --build build/forge-native`
(also built by the main project). The build copies the library into `tools/forge/forge/_native/`.

WebAssembly (see `web/README.md`): `emcmake cmake -S . -B build/wasm -G Ninja -DCMAKE_BUILD_TYPE=Release`, build,
`ctest --test-dir build/wasm` (the engine's tests and the page's logic, under Node), `node web/check.mjs` (wasm vs native,
needs a profile). `node --test web/tests/page.test.mjs` runs the page's tests alone (after a build: they need the modules).

CI (`.github/workflows/build.yml`) runs on push to main and on pull requests only once the repo is public (its jobs
skip while it is private: Actions minutes are counted), and by hand. It calls `packages.yml`, which builds, tests, packages and
tries each package on every system, then rehearses a release; `release.yml` calls the same for a `vX.Y.Z` tag (equal to
`project(... VERSION)`) and opens a draft GitHub release. What a release holds is one table, `FILES` in
`tools/release/release.py` (the checks and the notes come from it; its tests: `python3 -m unittest discover -s
tools/release/tests`): a new package goes there, in `packages.yml`, and in the README's table. The notes are made from the
commits' subjects, so an area new to them goes in `HEADINGS`. The application's update check picks an asset by the end of its name
(`UpdateChecker::packageSuffix`): no two may end alike. `pages.yml`
publishes the WebAssembly page (web/site + the modules) to GitHub Pages at pushes touching `web/`, `engine/` or `stage/`. Do not
trigger them by hand (`gh workflow run`, pushing a tag) unless asked.

## Architecture

**Data flow.** sample bank or Kontakt instrument → `tools/bench` renders measurement sessions
(`tools/bench/sessions/*.toml`) into `corpus/reference/<state>/` and `corpus/interactions/<state>/` →
`tools/forge` measures them (`forge pipeline`: analyze, modes, soundboard per velocity layer, release-curves,
release-noise, half-pedal, sympathetic, export) → `corpus/reference/<state>/modal-profile.bin` → the engine loads
it. `tools/profile` (`pianoforge-profile build`) chains bench + forge for an SFZ bank in one resumable command;
`tools/forge/monitor` is a JUCE window that follows/starts those builds.

**`corpus/` is local only and never committed** (commercial library EULA). States: `noire-dry` (Kontakt, default for
forge commands), `salamander-dry`, `in162-close`. A profile made from Noire must never be published or bundled.

**Engine (`engine/`, namespace `pf`, no framework).** `pf::Engine` (`engine.hpp`) is the interface every shell talks
to: `prepare()`/`release()` off the audio thread (may allocate), `process()` on the audio thread — **no allocation,
locks or I/O**. `pf::ModalEngine` holds one voice per MIDI note (no voice stealing), a shared soundboard bank, and
sympathetic free-string banks; its settings are `std::atomic` fields read each block or note-on, and profiles are
swapped with `install()` from the message thread. The long doc comment at the top of `modal_engine.hpp` is the
authoritative description of the model (layer blending, re-strike, dampers, sostenuto, sympathetic, tuning).
Resonator loops in `mode_bank.hpp` are written to auto-vectorise 8 lanes (AVX2 `-mavx2 -mfma` on x86-64, a generic
loop elsewhere, `-msimd128` in wasm). Also here: room/headphone model, upsampler, limiter, compressor, MIDI
sequence player, piano gestures, and the shared-memory channels to OBS (`audio_feed`, `look_channel`).

**Shells.** Each shell assembles its own sound chain around the engine, so a change to the chain or to an engine
setting usually has to be mirrored in several places:
- `app/` — `AudioHost.h` (device callback: MIDI gathering, engine rate division + upsampling above 50 kHz, room,
  reverb, tone, limiter, OBS feed, recording). `EngineSwitch.h` A/B-switches between `ReferencePlayer` (plays the
  corpus takes) and the modal engine. `MainComponent.cpp` is the main window; `ui/` holds the panels.
  Linux audio, beyond JUCE: `PipeWireAudio.cpp` is a JUCE device type of its own ("PipeWire", first in the list):
  a `pw_stream` rendered in PipeWire's RT thread, `node.force-quantum` asking the graph for the chosen block (it goes
  under `clock.min-quantum`, which `node.latency` does not), libpipewire dlopen'd (headers from the system or
  PipeWire 1.0.5's, fetched). `AudioDevices.cpp`'s `DeviceManager` (use it, not `juce::AudioDeviceManager`) puts it
  first and wraps JUCE's ALSA and JACK types so their PipeWire devices ask for the block too (`PIPEWIRE_ALSA`, or
  `PIPEWIRE_PROPS` around the JACK client's creation: PipeWire applies those variables after a stream's own
  properties, to every stream of the process, so they are only ever set around an opening, `linuxaudio::ScopedProps`).
  `LinuxAudio.cpp`: PipeWire's libjack preloaded for JUCE's JACK type, the audio thread made realtime (RLIMIT_RTPRIO
  or rtkit over sd-bus; rtkit's limit has the kernel kill a program whose realtime thread calculates 200 ms without waiting: `Breath`
  and `watchOver` hold it off; `AudioCycle.h` counts the load and the dropouts over all that the device asks at once, not block by block),
  PipeWire's clock read with `pw-metadata`. `PianoForge --audio-check` measures an output
  headless (see `Diagnostics.h`). `Mp3Encoder.cpp` uses Media Foundation on Windows and `libmp3lame` (dlopen'd)
  elsewhere.
  The desktop (Settings > Desktop, `DesktopIntegration` driving `DesktopBus.cpp`): GIO dlopen'd with its own minimal
  declarations (no glib headers needed): the portal's Inhibit, power-profiles-daemon's HoldProfile (system bus),
  org.freedesktop.Notifications, and an MPRIS server on a GLib thread of its own (commands posted to the message thread).
  `SingleInstance.cpp`: an abstract UNIX socket per user and settings folder (JUCE's single-instance mechanism is a
  TODO on Linux). `ObsFlatpak.cpp`: Flathub's OBS state through the flatpak CLI. `PianoForge --desktop-check` tries
  them all.
- `stage/` — the 3D piano, a program of its own (`pianoforge-stage`: C++, OpenGL 4.1 core, no framework; contexts by
  EGL device, WGL, CGL). `scene.cpp` is a pure function of an instant (notes to boxes, lights, sparks: the same live
  and in a video), `session.cpp` what is played live and which notes fall or rise, `renderer.cpp` and
  `shaders/*.glsl` the drawing, `serve.cpp` the live service. `StageChannel` (engine, a shared memory) carries the
  music to come, the transport (audio thread, by the feed's frame), the look and the pictures; who watches (OBS
  first, else the window) asks for each picture at its own pace, naming the feed's frame it will show. The moods
  (`moods.cpp`, `living.frag.glsl` the notes, `keys.frag.glsl` the keys, `panel.frag.glsl` glass's plain panel) are numbered
  by `Mood` in `scene.hpp`, whose order the application's list (`Stage::moodNames`) and the settings follow; from `summer`
  on they are drawn flat (`moods_drawn.cpp`, `drawn.frag.glsl`), but the last: `sober` says which have a mere panel behind them, no
  waves and nothing in the air, glass and tiles (`tile.frag.glsl` the blocks, `lanes.frag.glsl` their lanes). `mood_turn.hpp`: the change from
  one to another, and the mood that comes when it is played hard. Behind the piano, each mood but those two has a place in three
  dimensions, in metres (x right, y up, z away): `place.cpp` says where its camera is, what flies there (sprites, `distant` and
  `nearby`) and what happens in it (`Scenery::happening`, sixteen times four numbers whose meaning is the place's own), as a
  pure function of the instant too; `place_<mood>.frag.glsl` draws it by rays, with the tools of `place_common.glsl`. One text
  gives up to three programs: `place()` what is near, every picture; `beyond(d)`, under `FAR`, what is far, kept as a panorama
  of which a strip in 48 is drawn again each picture (read with `beyondAt`); `mapped(at)`, under `GROUND`, a map of the
  ground made once. The renderer knows them by those exact signatures. The place is drawn once a picture, never several points
  a pixel (`outline.frag.glsl` smooths its outlines), then seen through `window.frag.glsl`, which bends and darkens it behind
  the waves. Shaders are compiled aside (`Renderer::ready`), the last mood staying until the next can be drawn.
  A mood as it is shown is a `Worn`: one of the eighteen and a `StageMood` (`engine/include/pianoforge/stage_mood.hpp`), forty numbers
  that change nothing as they are made. `kStageMoodNumbers` is the one table of their names, limits and help: the file (`mood.txt`), the
  application's panel, `--tune` and the guide (`moods/README.md`, made with `--mood-numbers`; a test compares) all come from it, so a
  new number goes there, then where it acts (`Dye` for what flies, `lawOf` for the waves, `window.frag.glsl` for the place, `wearing`
  for the lights). At their defaults the pictures must stay the same to the bit. A mood may bring a picture or a place of its own
  (`own_place.cpp`, `place_own.glsl`): its file watched, compiled aside, tried small, timed, put away when too heavy.
  `pianoforge-stage --midi piece.mid --from 20 --moods` draws each mood once and says which is wrong (the program's test runs
  it; CI draws in software: two to four seconds a mood). The strikes' waves (`waves.cpp`: how each mood's goes out,
  `lawOf`; what leaps up where two of them meet, `meetings`; which others each stops against, `settle`) share one air:
  `air.frag.glsl` draws once a frame, in the notes' plane, by how much each point of it is pushed, how pressed it is, how hard
  two fronts stand against each other (head on, neither goes through the other: they are never added up as pictures), and
  everything else reads that picture (`airAt`, `airOver` in `common.glsl`): `waves.frag.glsl`, what each mood makes of them,
  the places, the notes, the sprites, the keys. An effect that spreads from a strike goes there, not in rings of its own. The virtual hands (`--hands 40`), in the order
  they are made: `hand_share.cpp` which hand plays what (the least costly sequence for two hands, by the costs of
  `obs/src/hand_share.hpp`, which the OBS keyboard uses too, one chord at a time; two staves are two hands unless
  `twoHandsIn` finds that no two hands would play them so, and a hand does not go over the other for a few notes),
  `hand_fingers.cpp` which finger (a beam search; its prices are set on what the methods teach; what no hand takes at once is
  broken, `atOnce`, and what comes sooner than an arm can be there waits for it, `timeFor`; a player's notes get theirs one
  by one, each with what may come after it, `guesses`), `hand_gesture.cpp` the movement (known music: the smoothest curve
  through the whole piece, solved in advance, then again side by side, once each hand knows where the other is, `makeWay`; a
  player's: where the hand should be now, `HandPlan::reach`, which `LiveHand` goes to; a thumb under the others goes no higher
  than they let it, `passUnder`; a hand with nothing to play, `Idle` in `hands.hpp`, waits on its own side or leaves, `--idle seconds`; how hard a note is struck, `Moment::force`, `raiseOf`, `dropOf`, `strikes`, says from how high
  and how fast a finger comes down, how high the hand flies and how much it gives, and the key's own fall follows it,
  `key_travel.hpp`: how a key goes down, bounces, and comes up in time to be struck again, one law for the key drawn, `press` in
  `scene.cpp`, and the finger on it, `HandPlan::keyAt`; a live layer, `Layer::live`, learns of a strike only once it is there), `hands.cpp` the bones and how far each joint goes (`posture`). `stage_hands_test` says what looks broken (`faultsOf`: a finger away from where the hand points, over
  its neighbour or folded in two, a wrist bent...) and how natural it is on any MIDI file given, known in advance and as a
  player's; to look at them, `--eye x,y,z --toward x,y,z --lens degrees --beside left|right`, and `--live`;
  `hands_common.glsl` is their solid (its `Hand` is `HandShape`, field for field), `hand.frag.glsl` their glass and what each
  mood makes of it, `handshade.frag.glsl` their shadow on the keys. Of flesh (`--skin amber`, or `50,45`: the tints are one
  table, `engine/include/pianoforge/skin_tints.hpp`, for the application's palette and the stage): a scan
  (`stage/assets/hand.mesh`, made by `tools/hand/make_hand.py` from a CC0 one, with Blender's Python module) that
  `hand_skin.cpp` moves with those same bones and two more, for the skin between the thumb and the index, `skin.vert.glsl`
  and `skin.frag.glsl` its light and its skin. The light of the place (`--lamp candles`, or numbers) is one table too,
  `stage_lights.hpp`: up to three lamps (`StageLight`), each mood's own (`kMoodLights`) and those with a name, and what the
  shaders and the palette make of them (`litBy`: a lamp's way is `at.xyz - p * at.w`, so that a far one and a near one are
  the same thing). No shadow map: what a bone hides of a lamp (`hides`) and of the room (`covers`) is in closed form in
  `hands_common.glsl`, for each point of the skin and, once a frame, for the keys (`handshade.frag.glsl`); the notes' light
  is stopped the same way. In the channel the lamps come after all the rest: what an OBS plugin already installed reads
  (`StageChannelHeader`) stays where it is. On a real
  piano (`--piano x,y,...`, `Request.placed`), `placedCamera` makes the camera from the keyboard's four corners in
  the picture (`piano_placement.hpp`, shared with the OBS plugin). `app/src/Stage.cpp` feeds it and starts the
  program when someone asks; it ends by itself. Try it without the application: `pianoforge-stage --midi piece.mid
  --size 1920x1080 --from 12 --seconds 5 --bench`, or `--raw -` into ffmpeg (bgra); `--card intel` picks another
  card. A film (`film.cpp`, `--film out.mp4`): the pictures `serve.cpp` would have shown, through the same `Session`, on a feed of
  its own that begins ten seconds before (the view, the hands and the mood settled), each written to FFmpeg's input. The application
  asks for one with a file (`pf::StageFilm`, `stage_film.hpp`; `--job`) and reads lines back (`picture 12 of 900`, `done`,
  `wrong ...`): `app/src/VideoExport.cpp` renders the sound beside it first, `ui/VideoPanel.cpp` is the window. FFmpeg is never
  bundled nor linked: a program run without a shell (`child.cpp`), found or said to be missing, its encoders tried in turn
  (`--film-tools`). A video behind the piano (`video.cpp`, the place `kVideo`) is read by it too, at `Look::music` when it follows the
  piece, else at `Look::clock`; only files, no address (`PF_ONLY_THIS_FILE`), and never in a mood that is sent.
  The 2D piano is the same program too (`--serve --flat`, `serve_flat.cpp`, on the channel `StageChannel::kFlat`; `flat.cpp` its OpenGL):
  the OBS plugin's keyboard, whose drawing the two share (`obs/src/keyboard_picture.cpp`, on a `Canvas`; the shader, OBS's `.effect`, put
  into GLSL as it is loaded). So a change to it is seen in both; its settings are the stream look's (`stream_look.hpp`). In the
  application: `FlatPiano.h`, `ui/FlatPanel.cpp`. To look at it: `pianoforge-stage --midi piece.mid --flat tiles --look "lanes=60" --raw -`.
- `plugin/` — `EngineRunner.h` is the plugin's copy of that chain (any block size, reports upsampler latency);
  settings are exposed as automatable parameters in `PluginProcessor.cpp`. It reads the application's settings file
  (to find its corpus): both get its location from `app/src/SettingsLocation.h`. VST3 everywhere, AU on macOS, LV2 on
  Linux; the host test runs both formats (JUCE's LV2 host: parameters travel with the audio, so a value set from the
  host is seen after a block, and `prepareToPlay` re-creates the instance).
- `obs/` — OBS sources fed by the app through shared memory; compiles `engine/src/audio_feed.cpp` and
  `look_channel.cpp` itself (without the engine's AVX2 flags). Built only when OBS/libobs is found, or alone
  (`cmake -S obs`): on a machine with Flathub's OBS (no libobs on the host), build and test it inside that OBS's
  SDK, `flatpak run --devel --command=sh com.obsproject.Studio -c "cmake -S obs -B build/obs-flatpak -G Ninja
  -DCMAKE_PREFIX_PATH=/app && cmake --build build/obs-flatpak && ctest --test-dir build/obs-flatpak"` (the sandbox
  sees the repository, not the host's `/tmp`; it needs `--device=shm` to see the host's feed). The keyboard's
  `.effect` must suit OBS's OpenGL translator too: no arrays of uniforms (OBS writes them as one value).
- `web/` — `src/exports.cpp` is a C API (`pf_*`); every new export must also be added to `EXPORTED_FUNCTIONS` in
  `web/CMakeLists.txt`. The page lives in `web/site/`: `host.js` (the module; shared by the audio worklet and the exports'
  worker), `sound.js` (settings and presets as commands), `app.js` (the interface). The module is built twice, plain and
  with relaxed SIMD (`simd::madd` in `mode_bank.hpp`); the page picks. No autopilot there (by choice). The 3D piano is there
  too: `stage/` compiled as a library (`pianoforge_drawing`; `gl_web.cpp` and `renderer_web.cpp` in place of the desktop's parts), its C
  API (`pfs_*`) in `web/stage/exports.cpp`, the export list in `web/CMakeLists.txt` as well; `stage-worker.js` draws on an
  OffscreenCanvas, `stage-planner.js` plans the hands (no threads: GitHub Pages sends no COOP/COEP). So a shader must
  be GLSL ES 3.00 as well as 4.10 (no implicit int to float, no `sampler2DMS` but under `#ifndef GL_ES`), and a change to the
  stage is seen in the browser too.

The rooms, listening positions, temperaments and factory presets are one table for all shells,
`engine/include/pianoforge/instrument.hpp` (the application's settings names as keys); the web build writes it as
`web/site/instrument.json`. A new sound setting used by a preset must be known to `app/src/Presets.h` and to
`web/site/sound.js` (a web test fails on an unknown one).

**Cross-language contracts** (change both sides together):
- `modal-profile.bin`: written by `tools/forge/forge/export.py` (`MAGIC = b"PFMODAL1"`, `VERSION`, tagged sections
  such as `LEVL`, `SYMP`, `DAMP`, `UNIS`), read by `engine/src/modal_profile.cpp`. Older profiles must keep loading
  and playing.
- Forge native kernels: `tools/forge/native/*.cpp` export `pf_native_version()`, which must equal `VERSION` in
  `tools/forge/forge/native.py`; on a mismatch the forge silently falls back to the (much slower) Python code.
  The Python implementation is the reference; tests compare the two. `PIANOFORGE_FORGE_NATIVE=0` forces Python.

**`improvisers/`** holds the autopilot's engines (Player > Autopilot), each a folder with an `improviser.json` and a
program that PianoForge runs beside itself. The protocol (JSON lines) and the manifest are in `improvisers/README.md`;
`lib/pianoforge_improviser.py` is the engines' side, `app/src/Improviser.cpp` (session), `Improvisers.cpp` (the list),
`ImproviserPlayer.cpp` (audio thread) and `PipedProcess.cpp` the application's: change both sides together. Nothing in
the application may name an engine. The models are never in the repository or the packages (three are non-commercial):
`manage.py` downloads them to the user's data folder. The self-test plays one whole (`PIANOFORGE_TEST_ENGINE=<id>`).

**`moods/`** is the gallery of the 3D piano's moods, a folder each (`mood.txt`, perhaps `picture.jpg` and `place.glsl`), shipped as the MIDI
library is. `app/src/Moods.cpp` lists the stage's, the gallery's and one's own (`Moods/` beside the settings), keeps how each is tuned,
sends and opens them (`.pfmood`, a zip); `ui/MoodEditor.cpp` is the panel. What comes from others is untrusted: only the three known
names are read from the zip, with their sizes held, pictures are measured before they are decoded, and `troubleInPlace` looks at a
place's text. A mood sent for the gallery is read before it is taken: its place runs on everybody's graphics card.

**`media/midi/`** is the MIDI library (`library.json` and 22 files from piano-midi.de, CC BY-SA 3.0 DE, not AGPL):
the app finds it beside its executable, in `<prefix>/share/pianoforge/midi` or its bundle's Resources
(`MidiLibrary.cpp`, Player > Library); the wasm build copies it to `web/site/midi`; the self-test reads every piece.

**`studies/`** are standalone scripts behind design decisions (precision, CPU budget, fits), not part of any
package. The design rationale lives in the French documents at the root; `Pré-analyse - Concept, forme et choix
techniques.md` is the "analysis document" that code comments refer to.

## Conventions

- Comments and docs are explanatory prose: they say what the code models and why, often with the measured figure
  that justified a choice. Keep that tone, and keep `README.md` / `docs/` / the analysis document in step with
  user-visible changes.
- Commit subjects are `Area: what changed, in plain words` (areas used so far include Forge, Lab, Room, Sympathetic,
  Web, OBS keyboard, OBS plugin, Profile builder, CI, docs), followed by a prose body explaining why and how it was
  checked.
- LF line endings everywhere (`.gitattributes`); MSVC builds use `/utf-8`.
- The repository is AGPL-3.0-or-later (`LICENSE`; `NOTICE.md` lists the third-party components and the banks'
  licences). Every source file starts with `SPDX-License-Identifier: AGPL-3.0-or-later` in its comment syntax (after a
  shebang or a doctype); a new file gets it too. Commits carry no Claude/AI attribution trailer.
