<img src="app/resources/logo.svg" alt="PianoForge" width="96" align="right">

# PianoForge

A concert grand piano simulator played from a MIDI keyboard, and a piano in 3D that shows what it plays. Cross-platform
(Windows, Linux, macOS: see Platforms), low latency (key to sound <= 10 ms, jitter <= 1 ms).

![The 3D piano playing Chopin's Fantaisie-Impromptu, from one mood to another](docs/images/stage-moving.webp)

**To play it**: the [releases](https://github.com/Wasabules/PianoForge/releases) have it for Windows, Linux and macOS, with a
free piano to load in it (what each file is: [Releases](#releases)); or [in the browser](https://geoffrey-lecoq.fr/PianoForge/), with
nothing to install.

Status: proof of concept. A calibrated hybrid modal engine plays modes measured on a reference corpus rendered from a sampled
grand piano (unison strings and their beating, the soundboard body, a short attack residual), with recording of every take and
technician-level settings; the listening lab switches between that reference and the modal engine while playing.

## In pictures

**The 3D piano** (Ctrl+B): the notes to come fall on a lacquered keyboard, in eighteen moods, most with a place, waves and
lights of their own, that can be tuned and shared; two hands play what is heard, a file's notes or yours, live. It is
drawn here, in OBS, over a film of your own piano too, and in videos.

![The 3D piano](docs/images/stage.jpg)

**Videos** (Player > Make a video): a piece or a passage of it with its sound, wide for YouTube or upright for Shorts and TikTok.

![Make a video, and two upright ones](docs/images/stage-video.jpg)

**The application** (Windows, Linux, macOS), playing a piece of its MIDI library, Debussy's *Clair de lune*: the
keys it plays, the strings that ring, the audio load, the piece's level along its length.

![The application playing Clair de lune](docs/images/app.png)

<table>
  <tr>
    <td width="56%"><img src="docs/images/app-tone.png" alt="Settings: tone and dynamics"><br>
      <sub>Settings: the touch, the sustain and the dampers, the lid, the output tone, a convolution reverb, and a
      compressor for what goes to a stream.</sub></td>
    <td width="44%"><img src="docs/images/app-room.png" alt="The room and the listening position"><br>
      <sub>The room around the piano (its volume, decay, brightness, width) and where it is heard from, on speakers
      or headphones.</sub></td>
  </tr>
  <tr>
    <td width="56%"><img src="docs/images/obs-keyboard.jpg" alt="Three looks of the OBS keyboard"><br>
      <sub>In OBS Studio: the piano's sound, its keyboard, lit as you play, in the look you give it (three of them here), and
      the 3D piano (<a href="obs/README.md">the plugin</a>).</sub></td>
    <td width="44%"><img src="docs/images/autopilot.png" alt="The autopilot"><br>
      <sub>The autopilot goes on from what was just played, or from a piece, and can be played along with. Its engine is chosen
      in a list: a few rules, or a model to download.</sub></td>
  </tr>
</table>

**The plugin** (VST3; AU on macOS, LV2 on Linux): the same engine, room and settings in a host.

![The plugin's editor](docs/images/plugin.png)

**In a browser**, at <https://geoffrey-lecoq.fr/PianoForge/>: the engine compiled to WebAssembly. Three steps lead to
the first note (a piano, the engine, the keys); the MIDI gallery gives each piece's facts and its credit. It has the
sound presets, the hammers' voicing, the tone, the convolution reverb, the temperaments, the recording and the exports
of the application, and its 3D piano: the eighteen moods as they are made, the hands of glass or of skin. The autopilot, one's
own moods, OBS and the videos stay the application's.

<table>
  <tr>
    <td width="50%"><img src="docs/images/web-gallery.png" alt="The web page's MIDI gallery"></td>
    <td width="50%"><img src="docs/images/web-sound.png" alt="The web page's settings: the hammers and the touch"></td>
  </tr>
</table>

![The web page, before the first note](docs/images/web-start.png)

The pictures come from the programs themselves: `PianoForge <piece.mid> --window-snapshot <file.png> [seconds]`
(the window, the piece playing silently; `--stage`: the 3D piano's, `--customise`: with its mood taken apart; `--video <file.mp4>`:
"Make a video" at work), `PianoForge --ui-snapshots <folder>` (the panels), `pianoforge-stage --midi <piece.mid> --then
neon@16.2,storm@19.4 --raw -` into FFmpeg (the one that moves), the OBS plugin's test (its keyboards), the web page driven in a
headless browser.

## Layout

| Folder | Content |
|---|---|
| `engine/` | Core, pure C++20 without framework: the `pf::Engine` interface, the modal engine (complex resonator banks, AVX2), the profile loader; `modal_render` (offline renders, CPU measurements). |
| `app/` | Standalone application (JUCE 9): listening lab with an 88-key keyboard, MIDI input, audio device selection. |
| `tools/bench/` | Reference bench (Python): renders a VST3 instrument through measurement sessions and checks the takes. |
| `tools/forge/` | Forge (Python): analysis and calibration, from the reference corpus to engine data. |
| `tools/profile/` | Profile builder (Python): a sample bank to a modal profile in one resumable command (`pianoforge-profile`). |
| `docs/` | Building a profile from a sample bank: the tool, the method, the checks. |
| `studies/` | Standalone computations and spikes behind design decisions (resonator precision, CPU budget, resynthesis). |
| `plugin/` | The VST3 instrument (JUCE): the same engine, room, headphones, output tone and limiter in a host. |
| `stage/` | The 3D piano (`pianoforge-stage`, C++ and OpenGL 4.1, no framework): glass notes falling to a lacquered keyboard, their light and reflections; a program of its own on the strongest graphics card, whose pictures go to the application's window and to OBS. The 2D piano's too, with the OBS plugin's own drawing. |
| `moods/` | The gallery of moods for the 3D piano: those that people made, with the guide to make one and to share it. |
| `obs/` | OBS Studio plugin: the PianoForge sound (on speakers, as heard or dry, its own level), keyboard (lit keys and pedals, rounded notes, lights and sparkles, with the sound), 3D piano and text sources, and chapter markers in OBS's recordings; fed by the application through shared memory. |
| `improvisers/` | The autopilot's engines (Player > Autopilot): their adapters, their installer and the protocol, for adding others. |
| `media/midi/` | The MIDI library: 22 piano pieces by Bernd Krueger (piano-midi.de, CC BY-SA 3.0 DE), from Bach to Debussy, in Player > Library and on the web page. |
| `web/` | The modal engine and its whole sound chain in WebAssembly, played from a browser page: <https://wasabules.github.io/PianoForge/> (it asks for a modal profile, kept in the browser). |
| `installer/` | The Windows installer (Inno Setup 6) and the update manifest it comes with. |
| `corpus/` | Rendered takes and plugin states. Local only, never committed (commercial sample library licences). |

## Build the application

Requirements: CMake >= 3.25 and Ninja, with Visual Studio 2022 (Windows), GCC 13 or later and JUCE's Linux
dependencies (Linux), or Xcode's command-line tools (macOS). JUCE is fetched automatically at configure time.

```
cmake --preset windows-msvc          # linux-gcc, macos-clang
cmake --build --preset windows-release   # linux-release, macos-release
build/windows-msvc/app/PianoForgeApp_artefacts/Release/PianoForge.exe
```

JUCE's Linux dependencies (Ubuntu 24.04):

```
sudo apt install ninja-build libasound2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxrandr-dev \
  libxinerama-dev libxcursor-dev libxcomposite-dev libxext-dev libxrender-dev libgl1-mesa-dev
```

On Linux, installed into a prefix, PianoForge gets its menu entry (which opens MIDI files too) and its icons:

```
cmake --install build/linux-gcc --component pianoforge --prefix ~/.local     # or /usr/local, as root
```

- Audio, from the lowest latency (Audio > Audio device type):
  - **PipeWire** (Ubuntu, Fedora and most desktops today; the default where it runs): PianoForge's own PipeWire
    device, Linux's counterpart of ASIO. The sound goes straight into PipeWire's graph, rendered in PipeWire's
    realtime thread at the block chosen, which the graph is asked to run at while PianoForge plays
    (`node.force-quantum`: under PipeWire's own minimum, `clock.min-quantum`, as well). Measured on a laptop's built-in
    output: 128 samples, about 5 ms from key to sound; 64, about 3 ms; 32 underruns there. Any output: the system's
    default (followed when it changes) or a sink by name. Nothing to install: libpipewire (0.3.64 or later) is loaded
    at run time, its headers taken from the system (libpipewire-0.3-dev) or fetched at configure time.
  - **JACK**: PipeWire's once its JACK library is installed (Debian and Ubuntu: `sudo apt install pipewire-jack`;
    Fedora and Arch install it as the system's libjack), loaded by PianoForge itself (no `pw-jack`), its block chosen
    the same way; or a JACK server's (`PIANOFORGE_JACK_LIBRARY` names its libjack). JACK's headers come from the
    system (libjack-jackd2-dev) or are fetched; `-DPIANOFORGE_JACK=OFF` leaves JACK out.
  - **ALSA**: its PipeWire device keeps four blocks of its own before PipeWire (about 8 ms more at 128), its block
    asked of the graph too (`PIPEWIRE_ALSA`); its other devices are the sound cards, which PipeWire holds while it
    runs. JUCE runs its ALSA thread at a normal priority: PianoForge makes it realtime, by the user's own limit (the
    audio group's `rtprio`) or else through rtkit, as PipeWire does.

  A realtime thread that calculates for 0.2 s without a rest gets its program ended by the kernel (rtkit's rule), without
  a word. A hard passage at 192 kHz in blocks of 256 came to that: PianoForge closed by itself. Its audio thread now rests
  for an instant when it is late, and falls back to a normal priority before that limit, for five seconds; the sound may
  crackle, the application stays, and says what to change (a larger block, the engine's rate).

  A graph that keeps a block of its own larger than PianoForge's (1024 frames against 128, say) asks for several blocks in a row, then
  waits: the load and the dropouts are counted over all that it asks at once, so that this wait is not taken for sound missed.

  Audio > PipeWire turns the asking off (the graph then keeps its own block, never under its `clock.min-quantum`)
  and shows what the graph does (its block, its rate, the latency to the device, its xruns); Audio > Performance
  advises. Settings saved with ALSA's PipeWire device move to the PipeWire device once, the block brought to 128.
  `PianoForge --audio-check [--type PipeWire|ALSA|JACK] [--device ...] [--rate ...] [--block ...] [report]` opens an
  output as the application does and measures it (blocks, waits, latency, xruns, the audio thread).
- MP3: LAME, loaded when it is installed (Debian and Ubuntu `libmp3lame0`, Fedora `lame-libs`, Arch `lame`).
- Settings in `~/.config/PianoForge` (in `$XDG_CONFIG_HOME` when it is set, unless there are already some in `~/.config`), recordings and takes in the XDG documents folder
  (`~/Documents/PianoForge`), what is deleted to the desktop's trash.
- Packages: `cpack -G DEB` (or `RPM`) in the build folder makes `pianoforge_<version>_amd64.deb` (or the .rpm): the
  application, its menu entry (with "Start a recording" and "Recordings and takes"), icons and AppStream metadata
  (`org.pianoforge.PianoForge`), and the VST3 and LV2 plugins in `/usr/lib/vst3` and `/usr/lib/lv2`
  (`cmake/packaging.cmake`). A package asks for the C library it was built against: build it on the oldest
  distribution aimed at (the CI makes them on Ubuntu 24.04). `tools/release/linux_archives.sh` makes the AppImage and the
  archives from the same build folder.
- Settings > Desktop, each part a setting, on by default:
  - the interface's size (automatic, or 100 to 200 %: XWayland may blur or shrink it under a 125 or 150 % desktop);
  - while playing (a note in the last ten minutes, a MIDI file, a recording): the screen kept on and no suspend (the
    desktop portal; a MIDI keyboard is no activity to the desktop), and the "performance" power profile
    (power-profiles-daemon, given back after ten minutes without a note or when PianoForge closes);
  - the MIDI player in the desktop's media controls (MPRIS: media keys, the shell's widget, a headset's buttons);
  - a notification when a recording is saved while PianoForge is in the background;
  - one PianoForge: a MIDI file opened from the file manager, or the menu's actions, go to the one running (a socket
    of its own, per user and settings folder);
  - a MIDI input named "PianoForge" for other programs (a DAW, a score editor, a sequencer): their notes as sent.
  `PianoForge --desktop-check [--hold <s>] [--notify]` tries each of them.
- A Bluetooth output (headphones, a speaker) adds 100 to 250 ms whatever the block: PianoForge says so (the output's
  name in Audio and in Audio > Performance). Only one PianoForge feeds OBS at a time (a lock on the feed, let go even
  by a crash).

Engine tests (no corpus needed) and headless self-test of the application (reference player, and the modal
engine when the corpus state has a profile):

```
ctest --preset windows-release       # linux-release, macos-release
PianoForge.exe --selftest corpus/reference/noire-dry/single-notes selftest.txt
```

## Platforms

Windows is where PianoForge is used and tested every day. The code is written for Linux and macOS too, and the
continuous integration (`.github/workflows/build.yml`: Windows, Ubuntu on a PC's processor and on ARM, macOS on Apple silicon and
Intel, the forge's tests, the WebAssembly build) builds it, tests it and tries its packages on all of them at every push to main and
every pull request once the repository is public, and by hand at any time (Actions > build > Run workflow, or `gh workflow run build.yml`); while
the repository is private, its jobs skip (minutes counted). On Linux it has run too (Ubuntu
26.04, GCC 15, PipeWire): every test, the application's self-test, the plugin in a host, and a free bank's profile
built from scratch and played (Salamander: the download, the renders and the forge in about 35 minutes). macOS has
not run it yet.

| | Windows | Linux | macOS |
|---|---|---|---|
| Engine | AVX2 | AVX2 (x86-64); the generic loop elsewhere | the generic loop on Apple silicon (not measured yet) |
| Audio | ASIO, WASAPI, DirectSound | PipeWire (its own device: ~5 ms at 128, ~3 ms at 64), JACK, ALSA | Core Audio |
| Audio thread | the driver's | PipeWire's or JACK's (realtime); ALSA's made realtime (the user's limit, or rtkit) | Core Audio's |
| Stream output (a second device) | WASAPI | ALSA | Core Audio |
| MP3 export | Media Foundation | LAME, when installed (libmp3lame) | LAME, when installed (Homebrew's lame) |
| Videos | FFmpeg, when installed (`winget install Gyan.FFmpeg`) | FFmpeg, when installed (the .deb and .rpm suggest it) | FFmpeg, when installed (`brew install ffmpeg`) |
| Settings | %APPDATA%\PianoForge | ~/.config/PianoForge | ~/Library/Application Support/PianoForge |
| Updates | the installer, from the app | the .deb, from the app; otherwise the release's page | the release's page |
| Installer | Inno Setup; an archive | .deb and .rpm by `cpack`; an AppImage and an archive; `cmake --install` (menu entry, icons) | a disk image, signed by no certificate |
| VST3 plugin | ~/AppData/Local/Programs/Common/VST3 | ~/.vst3 | ~/Library/Audio/Plug-Ins/VST3, and an Audio Unit |
| OBS plugin | built against the installed OBS, tested in libobs | a Flatpak OBS: built in its SDK, tested in its libobs (OpenGL); a system OBS: against libobs. The releases' serves both, from OBS 30.0 | a .plugin bundle (untried) |
| 3D piano | WGL, tried by the CI's build only | EGL on the graphics card itself, no display needed | CGL, tried by the CI's build only |
| OBS feed, stream look channel | shared memory (Local\\) | POSIX shared memory (a Flatpak OBS: `--device=shm`, see `obs/README.md`) | POSIX shared memory |

The timing checks of the tests (the room, the upsampler) are informative where `PIANOFORGE_NO_TIMING` is set (a
shared machine: the CI).

Play a MIDI file live: File > Open MIDI file (Ctrl+O), drop it on the window, or pass it on the command line
(`PianoForge.exe song.mid`); or one of the library's 22 pieces, Player > Library (Bach, Mozart, Beethoven, Schubert,
Chopin, Schumann, Liszt, Tchaikovsky, Grieg, Debussy: Bernd Krueger's performances from piano-midi.de, CC BY-SA 3.0
DE, each with the sustain pedal as played; previous and next go through the library). It plays to the sample with what the keyboards play, and is recorded with it.
Tracks... picks the parts to play (a part is a track's channel; drums off by default); -oct, -, +, +oct
transpose the file by semitones or octaves.

The player's buttons:

- previous and next file of the list. The list is the MIDI files of the folder opened from, or what the gallery
  shows when "Play with the engine" starts there. Previous, after the first 3 s of a file, goes back to its start;
- 5 s back and on;
- the speed, 25 to 200 %, with - and + by 5 %;
- auto-play: a file starts as soon as it is opened, and the next one starts at its end;
- repeat: off, all (the list from its start again), or one (the file).

Export (beside Open, or Player > Export as sound) writes the file as sound, in WAV (32-bit float or 24-bit), FLAC, MP3 or
Opus, faster than it plays and without playing it: the piano as it is set at that moment (engine, room, tone), the tracks,
the transposition and the speed chosen. At full level by default, its loudest moment at -1 dB; otherwise at the volume
heard, through the limiter. The button shows the progress, and stops the export.

**Make a video** (Player > Make a video, or the button under the 3D piano) writes the file as a film of the 3D piano with its
sound, ready for YouTube: the mood, the hands, the colours and the camera as they are in its window, the piano as it is heard.
The whole piece, or 15 seconds to 3 minutes from where the player is; in 1080p, 1440p or 4K, upright for Shorts and TikTok, or
square; 60 or 30 pictures a second, with a camera's motion blur or not. No picture is skipped, however slow the computer. On a
GeForce GTX 1660 Ti Max-Q, a film in 1080p takes about as long as it lasts, the motion blur some three times that.
To put the piano over a film of yours, *Background* leaves nothing behind it: transparent (ProRes 4444 in a .mov, for DaVinci
Resolve, Premiere, Final Cut, Kdenlive or Shotcut; 3 to 4 GB a minute), or green, blue or black for the editors that remove a
colour. The other way round, a mood can have a video of yours behind the piano (*Customise > Place > A video of yours*), a wood
fire that goes round or a clip in step with the piece: the film has both, and the clip's sound under the piano's if you want it.
The videos are written by FFmpeg, a free program that does not come with PianoForge: the window says whether it is there, and
how to install it.

Player > Autopilot (Ctrl+I) has an engine improvise: from what was just played, from the MIDI file open in the player
(taking over from where it is, or after its first half minute), or from nothing. How many notes, how loud and how
surprising it plays can be changed while it plays; Finish brings the piece to its end. Its notes go to the piano as if
played, so they can be recorded, saved (Ctrl+S) and played along with. The engine is chosen in a list: Aria, RWKV-7
piano, musicAR-S and its large version musicAR-L are models, installed from the window from their authors (all but Aria
are not for commercial use), and Broken chords is a few rules with nothing to download. Others can be added as folders, without a change to
PianoForge: [improvisers/README.md](improvisers/README.md). Engines need Python 3.11 or later on the computer.

Under the position, the level along the piece shows where it is loud. It is read from the recording next to the
MIDI file (the same name: WAV, FLAC, MP3, Opus, or a take's render); without one, it is estimated from the notes'
velocities. A click on it moves there.

Presets saves the whole instrument under a name (the engine and its settings, the tuning, the room and the
listening position, the curves, the volume) and switches between them; Presets > Export settings / Import settings
keeps them, the curves and the rooms of one's own in a .pfsettings file (the audio device and the folders of the
computer are left out).

A safety limiter at the output (Audio > Output) keeps everything heard, recorded and streamed under -1 dBFS, with
no latency and untouched while under it.

Keyboard > Pedal curve shapes the MIDI keyboard's sustain pedal like the velocity curve (the travel it really
covers, where the half pedal falls); the Pedal button fills with the pedal's travel. Rooms and listening positions
can be saved under names of your own (Room window: Save..., Delete; Engine > Room presets).

The modal engine models each note's coupled strings (Weinreich): the soft pedal (CC67, the N key) makes the hammer
miss a string, and Engine settings > Unison tuning draws the strings together (0 %: no beating) or apart.

One string per note: a note struck again strikes its string while it rings, and the strikes add up (repeated notes
with the pedal down build up as on the reference); the hammer absorbs part of the vibration over its contact
(Engine settings > Re-strike absorption, 50 % fitted on the reference). No voice is ever taken from another note:
the 88 notes can ring at once.

Record (Ctrl+R) writes the sound live as a 32-bit float WAV; when it stops, the formats ticked in File > Record
formats are made from it in the background: WAV 24-bit, FLAC 24-bit, MP3 320 kbit/s (Windows' Media Foundation
encoder), Opus 192 kbit/s; plus the MIDI, aligned to the sample. Recordings go to Documents/PianoForge/Recordings.
By default (File > Start recordings at the first note) Record arms: the recording starts 0.25 s before the first
note, no silence before the music.

Keyboard > Piano gestures: keys struck together that no piece asks for, or one key struck twice quickly, played on
the MIDI keyboard, do what is chosen there (learned by playing them): arm or stop a recording (A0 + A#0 + B0 by
default; stopped so, it ends before the gesture's notes), save the last take (C8 twice, without the gesture), play or
pause the MIDI file (A0 twice), and in OBS through the plugin: start or stop the recording (A#7 + B7 + C8), the
stream, add a chapter marker, change scene; and the 3D piano's next mood (A#0 twice) or the one before (B0 twice). The on-screen keyboard marks the gestures' keys (a dot, two for a key
struck twice); the mouse over one says what it does.

Audio > Stream look (OBS keyboard, 2D piano): the look of the OBS plugin's keyboard, set here as in OBS's properties, in tabs
(keyboard, colours, notes, lights, sparkles, velocity, powerful chords) with the styles and a way back to the defaults,
and its preview as OBS renders it (while OBS runs with the plugin). Each side follows the other: an edit here reaches
every keyboard synchronised in OBS, one there comes here, the newest wins; a look set while OBS is closed reaches it
when it starts.

Audio > 2D piano (Ctrl+Shift+B): that same keyboard in a window of PianoForge's, without OBS: the same drawing, the same look, in the
room the window gives it, wide or upright, or on the whole screen (F11, or a double click). *Falling*, the notes of the MIDI file
or of the autopilot come down to their keys before they are heard, in the hand's colour; what you play yourself still rises, over
them. *Notes of*: light, the rounded bars that glow, or tiles, plain blocks with a little relief, light for the white
keys and dark for the black ones. *Lanes* draws a dark
sheet over the keys, with a lane for each and a line between the octaves. The style *Tiles* is all of that at once, the look of the videos
people learn a piece from. These are settings of the stream look: the OBS keyboard has them too.

![The 2D piano, in tiles](docs/images/piano-2d.jpg)

Audio > 3D piano (Ctrl+B): the piano as the tutorial videos show it. The notes of the MIDI file open in the player, or
of the autopilot, fall as bars of glass with a light in them, to the keys they play, over a keyboard of ivory and
black lacquer that takes their light and mirrors them; what you play live rises from the keys, since nobody knows it
in advance. The window has the keys shown (all of them, fewer, or following the music), the picture's shape (wide or
upright), how long ahead the notes are seen, the camera's angle, and the mood; the colours, lights, bloom, reflections
and sparkles are the stream look's. A double click (or F11) fills the screen. In OBS, the source "PianoForge 3D piano" shows
the same at the canvas's size, wide or upright, over a camera if its background is transparent, in step with the sound.
It is drawn by a program of its own, `pianoforge-stage`, on the strongest graphics card (on a laptop with two, whichever
OBS runs on), only while someone watches: about 4 ms a picture in 1080p on a GeForce GTX 1660 Ti Max-Q, the copy back
included, about 25 ms on an Intel UHD 630 (the outlines alone smoothed). It makes a video by itself too:
`pianoforge-stage --midi piece.mid --size 1080x1920 --samples 16 --mood fire --film piece.mp4 --sound piece.wav` (16 pictures
averaged into each: motion blur, a lens's depth of field).

The mood changes what the notes are made of, what a strike throws up, the place behind the keyboard and how the keys are
dressed: glass (the plain one), water (a reef under the sea), fire (a plain of lava and its volcano), nature (vines that
flower as they play, in a forest with a stream), cosmos (a planet and its rings, drifting stones, nebulae), storm (a heavy
sea, a lighthouse, lightning down to the keys), ice and snow (a frozen lake under the northern lights), liquid gold (a hall
flooded with it), liquid neon (a street at night, driven along), cherry blossom (a lake, a red bridge, a mountain). A chord
strikes harder than its notes one by one. The two hands keep their own colours in all of them.

Seven more are drawn, flat and in tones, as an animated film's pictures: summer sky (carp streamers over a wide country and
its high clouds), festival (paper lanterns along a river, and fireworks), comet (nightfall over a lake and a lit town), tide
(lights over a sea that a small train crosses), magic (ribbons, hearts, magic circles and a castle in the clouds), aura
(energy, a canyon whose ground cracks) and concert (light bars, a hall, a crowd).

And one is as plain as can be, for who wants to read the notes and nothing else: tiles, solid blocks of one colour that fall
down a lane for each key, those of the black keys narrower and much darker, a line between two octaves, a shadow under each block for
all depth. No place, no waves, a few sparks at the strike (*Sparkles*, in the stream look, takes them away).

![Tiles, with the hands](docs/images/stage-tiles.jpg)

These places are not pictures behind the piano: each has its depth, seen from an eye that moves a little, so that what is
near slides over what is far, and the water, the ice or the wet street mirror the rest. Things live there by themselves, never
twice the same: trains and cars go by, flocks turn, a whale crosses, shooting stars fall, rockets go up and burst each in its
own way. And the music is felt there: the more is played, the more of it there is, a strike lights what is around it, and a
hard chord sets something off, a firework, a geyser of lava, a carp or fish that leap, birds that fly up, a star that bursts.
What a place shows at a given instant of a piece is the same each time, live and in a video. A picture takes 3 to 5 ms in
1080p on the same GeForce, the outlines alone smoothed; on an Intel UHD 630, 16 to 31 ms in 720p, where glass (9 ms) is the
one to choose.

![Nine of the places](docs/images/stage-places.jpg)

In every mood but the plain glass, a strike sends out a wave, the wider, the quicker and the brighter the harder the key is
struck, and all the waves are in one same air. Where two meet, neither goes through the other: they bend, press against each
other and stand, a wall of light between them, and what the mood is made of leaps up along it: drops, embers, petals, shards
of ice, hearts, a bolt of lightning. What is in that air goes with it: the notes shake as a wave passes, the sky and the
stars bend, the lake and the sea ripple, the grass bows, and the lacquer of the keys mirrors it. Each mood makes its waves of
something else: clouds of a nebula, flames, frost, tubes of light, rings on the water, smoke, strokes of a brush. The place
darkens a little behind them, so that they are seen over a bright one too.

![Two notes whose waves meet, in six moods](docs/images/stage-waves.jpg)

A mood gives way to the next in a second and a half, the new one rising from the keys. It changes with the list, with Page
Down and Page Up, or from the piano with two gestures (*Tour...* says which moods they go through), and by itself: *When
loud* names a mood that takes over while you play hard, and leaves a few seconds after it is calm again; the dial beside it
says how hard. The very first time a mood is chosen on a computer, the graphics card's driver needs a second or two to prepare
it: the one that is there stays meanwhile, and the picture holds still for about half a second before the new one rises.

![Six of the drawn moods](docs/images/stage-moods.jpg)

**Moods of your own.** *Customise* takes the mood shown apart beside its picture, and all that is changed is seen at once: what
flies (petals, stars, lanterns, hearts... how many, how large, how far, how long, in what colour), what drifts in the air, the
force and the length of the waves, the place behind (that of another mood, none, darker, in other colours, slower, out of focus),
the lights, a colour for each hand, and lamps for that mood alone. It is kept, mood by mood; *Original* puts everything back.
*Save as...* makes a mood of your own of it, in the list with the others, in the tour and in *When loud*. It may have a picture or
a video of yours behind the piano, or a place you program yourself, in GLSL: each time the file is saved it is shown, what is wrong with it is
said with its line, and one too heavy for the card is drawn smaller, then put away. *More...* sends a mood to somebody in one
`.pfmood` file, or opens one (or drop it on the window); before a place that somebody programmed, it asks. Four moods made this way
come with it, under *From the gallery*, and yours can join them: [moods/README.md](moods/README.md) says how.
(`--mood path/to/folder` for a file drawn by itself, `--tune "shape=petal; thrown=200"` over any mood.)

![A mood taken apart beside its picture](docs/images/stage-customise.jpg)

*Hands* adds two hands that play what is heard, *of skin* or *of glass*. Of skin, they have their nails, the folds of their
joints, their veins, and their tendons, that stand out as a finger goes up; the notes light them, and a finger before a
bright note reddens at its edge. The colour beside them opens a palette of twelve skins, from porcelain to ebony, with two
dials for one of your own: how deep it is, and what it leans to, rose, gold or olive. Of glass, light runs up their bones at
each strike and each mood makes them of something else; the slider goes from clear glass to full hands.

The notes of a file or of the autopilot are known in advance, whether they are shown falling or rising. Each hand plays what
is written on its staff, but for the few notes that would send it over the other one: that one, already there, takes them
with a finger. A file with a single track, or with the tune in one track and all the rest in the other, is shared the way
two hands would play it. Each note gets the finger a pianist would take, and the hands' whole movement is reckoned before it
begins: a finger goes up ahead of its note and falls on its key, the hand gives under it and springs back, the thumb passes
under the others in a scale or an arpeggio, low until it is out, one finger bounces on a repeated note and the others take
turns when it goes too fast for one, a leap is thrown over the keys and is there in time, a chord that no hand takes at once
is broken from the bass up, and what comes sooner than an arm could be there waits for it, a tenth of a second at most. The
hand points where its forearm does; rather than strain, a finger slides along its key, and lets it go when the hand has to
leave. Where the two hands meet they sit side by side, each reaching with its nearest finger, a free thumb tucked along its
own hand; one goes over the other only where the music is truly written so.

A hand that has nothing to play for a while does not follow the other one about. It goes to the middle of its own side of the
keyboard and waits there, still, when its next notes come within six seconds; for longer it leaves the picture, and is back
before they do. The list beside the hands' says otherwise if you like: always wait there, or always leave.

How hard each note is struck shows in the hand, live too. Soft, a finger is laid on its key and presses it: in a scale it
leaves it by some 2 cm, and comes down at a quarter of a metre a second. Loud, it is thrown at the key from 5 cm, six times
as fast; in a chord the whole hand goes up, falls with it, gives under the blow and springs back. And the key itself goes down
as fast as it is struck.

The same key struck again and again comes up between two strikes, as a real one must, up to ten times a second and more, even
where a file holds the note until it is struck again. Live too, where a keyboard often tells that a key was let go only a
fiftieth of a second before it is struck again. Struck frankly, a key bounces a little on its felt, and again at the top once it
is let go; played softly it does not.

Played live, nobody knows your next note nor your fingers: the hands follow your keys as they go down, a finger stays on
what you hold, and they are ready for what most often comes next, a scale that goes on or a passage you have already played;
sometimes with another finger than yours, and a fraction of a second after you in a leap.

The camera is raised when they are asked for: from the front, the knuckles hide the fingers. On the same GeForce, they cost
some 1.5 to 2 ms more a picture of skin, 2 to 3 of glass. (`--hands 40` for glass and `--hands 40 --skin amber` for skin, or
`--skin 50,45`, its two dials, for a file drawn by itself; `--live` draws them as if someone were playing it.)

![The hands, of skin](docs/images/stage-hands-skin.jpg)

![The twelve skins](docs/images/stage-skins.jpg)

![And of glass](docs/images/stage-hands.jpg)

*Lamps* is the light of the place, on the keys and on the hands: the black keys throw their shade on the white ones, a
finger on the next one and on the keys under it, and the notes' own light stops at the fingers in its way. Each mood has a
light of its own: the lamp of a piano for glass, two flames for fire, a moon over the tide, a pink sign and a blue one for
neon, three spots for the concert. Or choose one for all of them, among twelve (piano lamp, daylight, studio, low sun,
candles, moonlight, spotlights, neon signs, lagoon, rose and gold, red room, and the notes alone), or make your own of up to
three lamps. Drag them over the small keyboard to where they should stand, and turn the dials of the one you hold: its power,
its warmth from the blue of the sky to a candle, a colour and how much of it, how near it is (far, it lights every key the
same; near, what is about it), how soft its shades are, how much it flickers; then, for all of them, how dark the shades
are. (`--lamp candles` for a file drawn by itself, or in numbers: `--lamp 58/46,0,318,55,-86,34,45,45,0/46,0,190,60,86,34,45,45,0`
is the neon signs: the shades, then for each lamp its power, warmth, colour, how much of it, side, height, nearness, softness
and flicker. `--light 80` is the notes' light.) Each lamp more costs 0.3 to 0.5 ms a picture.

![One passage under six lights](docs/images/stage-lamps.jpg)

*Smoothing* is the anti-aliasing: off, the outlines alone (4 or 8 points a pixel), or everything (the same, each point drawn
for itself), which also calms the thin lines of light between the keys, the reflections and the notes. "Everything, 4x", the
one to begin with, takes 3 to 9 ms a picture in 1080p on the same GeForce, 8x up to 14 ms. A card that cannot follow falls
back to the outlines by itself, and the window says so.

The keys take the notes' light and mirror them, the black ones above all: *Reflections*, in the stream look, says how much.
Four moods also have light in the joints between the keys: fire (embers), liquid gold (an edge), liquid neon and concert.

**On your own piano.** In OBS, with a camera that films the keys, the notes can fall on the real keyboard, and the light
on the real keys, behind your hands: in the "PianoForge 3D piano" source, tick *On my own piano*, choose the camera, then
*Find the keyboard in the picture* (or drag four marks to the corners of the keys with the mouse). *Measure the camera's
lateness* while you play makes the lights and the sound wait for the picture. Snow, rain and petals fill the whole room. The camera can be anywhere the keys are seen, from the
side, from above, in a mirrored picture; the instrument must send its MIDI to PianoForge. Details in `obs/README.md`.

File > Gallery (Ctrl+T) holds the recordings (Ctrl+R) and the takes (Ctrl+S). Each is one item, whatever its
formats (WAV, FLAC, MP3, Opus, MIDI). The window has:

- on the left, the collections: everything, recordings, takes, not named yet, then one per piece;
- on top, the search (piece, composer, tags, notes, name) and the filters: formats, date, rating, length, size;
- in the middle, the list, sorted by any column (more columns from the header's menu);
- on the right, what is known of the selection: piece, composer, tags, a rating of 0 to 5 stars, notes. Apply sets
  them on every item selected; a field left as it was keeps each one's own. With a piece, Apply also renames the
  files from the name pattern and moves them to the piece's folder;
- below, listening and the actions. Listen to one (Space), or to two in A/B from the same instant (A and B switch
  between them with a 10 ms crossfade). Play one through the engine from its MIDI, render it again with the settings
  heard now, rename it, show it in its folder, or delete it (to the recycle bin).

What is listened to there is heard only: neither recorded again nor streamed. What is known of an item is kept next
to its files, in `<name>.json`, and follows them.

When a recording stops, a window asks what was played: the piece (those played before are suggested), its composer
(filled in from an earlier recording), tags and a rating. Save names the files; Escape keeps the automatic name (the
date and time); Discard sends the files to the recycle bin. The conversions to MP3 and the other formats wait for
the name, so they are made under it.

Settings > Recording and naming holds:

- the shortest recording kept, 30 s by default. A recording stopped before it is a draft: not kept, its sound sent
  to the recycle bin. Takes saved with Ctrl+S are always kept;
- whether to ask for a name when a recording stops;
- the name pattern. Its tokens are {piece}, {composer}, {date}, {time}, {n} (the recording's number among the
  piece's) and {tags}. An empty token takes the separator before it away;
- a folder per piece.

When the device runs faster than 50 kHz (the Windows mixer can impose 192 kHz), the engine runs at the device's
rate divided by 2, 4 or 8 (44.1 or 48 kHz) and its sound is brought up to the device's: Audio > Engine rate. Set to run
at the device's own rate, it comes back to this by itself, and says so, when the machine does not keep up.

A room around the piano, heard from a listening position (the engine's sound is the piano heard from the keyboard,
1 m away; further, the direct sound falls as 1/r, loses its highs to the air and narrows, and the room's energy
follows Barron's revised theory): the Room button in the toolbar, its settings in Engine > Room settings (Ctrl+M).
No latency on the direct sound. Heard, recorded, streamed and in take renders alike.

On headphones (Room window: Heard on, or Ctrl+H), the piano is in front of you rather than inside your head: each
side of it reaches both ears, the farther one later and duller (a spherical head: Woodworth's delay, Brown and Duda's
shadow, equalized for a source in front, and levelled so that the sound is no brighter than on speakers), the
room's reflections each from where they come, and the tail as coherent between the ears as a diffuse field. Room on
or off.

Every setting is in one window, Settings (Ctrl+,), its sections on the left: Engine (Ctrl+E), Tone and dynamics
(Ctrl+D), Room (Ctrl+M), Audio, MIDI and streaming, Piano gestures, Stream look. The preset bar on top holds two
kinds of preset, also listed in the Presets menu:

- Factory presets. They set the sound only (what the engine models, the voicing, the touch, the tone, the room and
  the listening position), and leave the tuning, the volume and the curves alone. There are ten: As measured,
  Concert hall front row, Soft and round, Softened (bright banks), Bright and present, Jazz club, Night practice,
  Stream, Cathedral, Old upright.
- Your presets. Each holds the whole instrument, and can be saved, replaced or deleted.

The bar marks a preset as modified once the sound moves away from it, and Revert applies it again.

Shaping the instrument and the output, at 0 or 100 % the sound as measured, bit for bit:

- Voicing (Engine section): the hammers needled or hardened per register (bass, middle, treble), a shelf on each
  voice's whole sound from a chosen partial up, following the velocity by a share. Above middle C that partial comes
  down with the note (the fourth at C4, the second at C6), so that the treble's voicing is heard in the treble.
- Tone and dynamics (its section):
  - Touch and resonance (the modal engine): the dynamic range, the sustain length, the damper speed, the attack's
    softness and length, and the lid (open, half stick, closed).
  - The output tone: bass, presence and air.
  - A convolution reverb: an impulse response from a WAV file of your choice, beside the room, with its level and
    the room's.
  - A stream compressor: it works on what leaves for OBS and the mirror output only; what is heard and recorded
    stays as it is.

  The first three are in the instrument presets and the take renders. The plugin has the voicing, the touch, the
  lid and the output tone as parameters, and the factory presets as its programs.

In a browser (WebAssembly: the same engine, sound settings and presets, 3D piano, Web MIDI, recording): see `web/README.md`.

Offline render of a MIDI file, through the reference player or the modal engine:

```
PianoForge.exe --render take.mid take.wav corpus/reference/noire-dry/single-notes [--engine modal]
```

## VST3 and LV2 plugins

On Linux the same plugin is an LV2 one too (Ardour, Carla, Qtractor, Zrythm): `cmake --build --preset linux-release
--target install-lv2-plugin` copies `PianoForge.lv2` to `~/.lv2` (URI `urn:pianoforge:piano`), and `ctest -R
plugin_host_lv2` runs the host test through JUCE's LV2 host. CLAP is not built: it would take free-audio's
clap-juce-extensions, an outside dependency to vet first.

### VST3

```
cmake --build --preset windows-release --target install-vst3-plugin
```

builds `PianoForge.vst3` and copies it to the per-user VST3 folder (`%LOCALAPPDATA%\Programs\Common\VST3`, which
REAPER scans; FL Studio and others may need it added to their plugin folders), no administrator rights needed. A
host that has it loaded keeps its copy (moved aside) until it loads the plugin again; rescan the plugins in the
host the first time. The installer offers it too.

- The sound is the application's: the modal engine, the room and the listening position (headphones included), the
  output tone, the limiter, with the same settings as automatable parameters (volume, what the engine models,
  sympathetic level, unison tuning, re-strike absorption, the hammers' voicing, the dynamic range, the sustain, the
  dampers, the attack, the lid, room, distance, keep loudness, speakers or headphones, bass, presence, air, A4,
  temperament, limiter). The application's factory presets are its programs (the host's preset list, or the Preset
  menu in its window): the sound only; the tuning, the volume, the limiter and the curve stay.
  MIDI: notes, CC64 continuous sustain, CC66 sostenuto, CC67 soft pedal. A velocity curve of its own, drawn, or the
  application's (Keyboard > Velocity curve) copied in.
- The modal profile is never inside the plugin: it plays the one of the application's corpus (its settings say
  where), or a `modal-profile.bin` chosen in the plugin (Choose profile...), whose path the project keeps. It loads
  in the background, once per process for every instance.
- Any block size, sample-accurate MIDI. Over 50 kHz the engine runs at 44.1 or 48 kHz as in the application and is
  brought up to the host's rate: a latency of 127 samples at 192 kHz, reported to the host. None otherwise.
- Tested as a host loads it (`ctest -R plugin_host`, `plugin/tests/host_test.cpp`): the same sound as the engine,
  blocks of 1 to 512 samples, automation, headphones, a project saved and opened again, a host at 192 kHz, the cost.
  `PianoForgePluginTest <PianoForge.vst3> --show-editor 10` opens its window.
- The engine needs a processor with AVX2. VST3 only for now (CLAP later).

## The Windows installer

With Inno Setup 6 installed:

```
cmake --build --preset windows-release --target installer
```

makes `build/windows-msvc/installer/output/PianoForge-<version>-setup.exe` (the version is the project's, in the
root `CMakeLists.txt`), with `latest.json` (the update manifest) and the installer's SHA-256 next to it, and
the same in archives (`PianoForge-<version>-windows-x64.zip`, which needs no installing, and the OBS plugin alone). The
installer holds the application, the Visual C++ runtime it needs (next to it: nothing else to install), the VST3
plugin (in the VST3 folder of every user, or of the current user) and, optionally, the OBS plugin (when OBS Studio is installed; a plugin OBS is using moves aside and the new one loads at
its next start). It installs for the current user without administrator rights (`%LOCALAPPDATA%\Programs\PianoForge`),
or for every user if chosen. Settings, takes and recordings are never touched, by an update or an uninstall.
It never holds the corpus nor a profile calibrated on it (the build refuses anything but the files it knows): the
installed application asks for its corpus (File > Change corpus). Not code-signed: Windows SmartScreen warns
about it the first time.

## Releases

A version tag makes a release (`.github/workflows/release.yml`): set the version in `CMakeLists.txt`
(`project(PianoForge VERSION x.y.z)`), commit, then `git tag vx.y.z && git push origin vx.y.z`. The workflow checks
that the tag is that version, builds, tests, makes the packages, tries each of them, and opens a **draft** release with:

| Asset | For |
|---|---|
| `PianoForge-x.y.z-setup.exe` | Windows 10 and 11: the application, the VST3 plugin, the OBS plugin (built against OBS 33.0.1) |
| `PianoForge-x.y.z-windows-x64.zip` | the same without installing: a folder to unpack, the VST3 plugin beside it |
| `PianoForge-x.y.z-OBS-plugin-windows-x64.zip` | the OBS plugin alone |
| `PianoForge-x.y.z-macOS-arm64.dmg`, `-macOS-x86_64.dmg` | macOS 11 and later, on Apple silicon or Intel: the application, VST3 and AU |
| `pianoforge_x.y.z_amd64.deb`, `_arm64.deb` | Ubuntu 24.04 and later, Debian 13: the application, the VST3 and LV2 plugins |
| `pianoforge-x.y.z-1.x86_64.rpm`, `.aarch64.rpm` | Fedora 40 and later: the same |
| `PianoForge-x.y.z-x86_64.AppImage`, `-aarch64.AppImage` | any other Linux as recent: the application in one file |
| `PianoForge-x.y.z-linux-x86_64.tar.gz`, `-linux-aarch64.tar.gz` | the same in a folder, with the VST3 and LV2 plugins |
| `PianoForge-x.y.z-OBS-plugin-linux-x86_64.tar.gz`, `-linux-aarch64.tar.gz` | the OBS plugin for OBS 30.0 and later, the distribution's or Flathub's, and what installs it |
| `PianoForge-x.y.z-web.zip` | the browser version, to serve oneself |
| `salamander-grand-v3.modal-profile.bin` and `.json` | the piano: a profile from a free bank and its credit (the Salamander Grand Piano V3, CC-BY 3.0), the same from one release to the next |
| `SHA256SUMS` | every asset's SHA-256 |

(v0.1.0, the first, has the installer, the .deb, the .rpm, the piano and an archive for Apple silicon.) That table is
`tools/release/release.py`'s: it refuses a release where a file is missing, unexpected, too large, or holds a corpus or a
profile, and writes the notes, the downloads then what changed since the last tag, by area, from the commits' subjects.
Read them and complete them, then publish the draft: only then does Help > Check for updates see it.

**No surprise on the day**: the same packages (`.github/workflows/packages.yml`) are made at every pull request, and
tried where nothing of PianoForge's is: the installer run, its application started, then uninstalled; the disk image opened;
the .deb, the archive and the AppImage started in a bare Debian 13, the .rpm in the latest Fedora; the OBS plugin's calls all
found in Debian's OBS. A release is then rehearsed: its files checked, its notes in the run's summary. The packages stay two
weeks on the run's page, to try a pull request without building it. The same trial at home, with Docker:
`tools/release/linux_archives.sh build/linux-gcc x.y.z <folder>`, then `tools/release/try_linux.sh <folder> x.y.z` (the .deb and
the .rpm of `cpack` put in that folder).

Nothing is signed by a certificate, so Windows' SmartScreen and macOS's Gatekeeper ask for a confirmation at the first
start. Each file has GitHub's attestation that this repository's workflow built it: `gh attestation verify <file> --repo
Wasabules/PianoForge`. No package holds a corpus or a profile: the piano is an asset of its own, and only from a free bank.

## Updates

Help > Update settings: the address to look at. PianoForge proposes its own releases'
(`https://api.github.com/repos/Wasabules/PianoForge/releases/latest`); until it is saved there, nothing is looked for and
nothing leaves the computer. Then Help > Check for updates, or at start once a day if ticked. A newer version is offered (skip
this version, later, or):

- **Windows**: install. The installer is downloaded to the temporary folder, its size and SHA-256 checked, PianoForge closes, the
  installer runs silently and opens it again.
- **The .deb** (Ubuntu, Debian): install. The package, checked the same way, goes to the system's software installer (which asks
  for the right to install it), and PianoForge is restarted once it is in.
- **The .rpm, the AppImage, the archives, macOS**: the release's page opens, to take the new file as the first one was.

On Linux an https address is read with the system's libcurl (`libcurl4t64`, `libcurl`; every desktop has it), loaded when it is
needed. Another address will do, https or a file: a GitHub release's
(`https://api.github.com/repos/<owner>/<repo>/releases/latest`: the asset ending in `-setup.exe`, `_amd64.deb`, `_arm64.deb`..., its
digest or a `.sha256` asset), or an update manifest (`latest.json` as written by the installer build; on Linux its `deb` entry: `url`,
`sha256`, `size`; its `url` may be relative to it, or set at build time with `-DPIANOFORGE_UPDATE_BASE_URL=https://...`). A fork
proposes its own with `-DPIANOFORGE_UPDATE_ADDRESS=https://...`. `PianoForge.exe --check-update <address> report.txt` reads an address
and checks its installer without running it.

## Reference bench

```
python -m venv .venv
.venv\Scripts\python -m pip install -e tools\bench
.venv\Scripts\python -m unittest discover -s tools\bench\tests
.venv\Scripts\bench --help
```

See `tools/bench/README.md`.

## Reference banks

The engine was studied on one commercial library; free sample banks are references too, rendered by the bench's SFZ
player through the same sessions and measured by the same forge. The three banks are kept as references; which one
the published sound rests on is decided at the end of the project (a profile built from a free bank can be published,
with its credit).

| Bank | Piano | Recording | Licence | Corpus state |
|---|---|---|---|---|
| Noire (Kontakt) | Yamaha CFX | Native Instruments | commercial (EULA): the renders and the profile stay local | `noire-dry` |
| [Salamander Grand Piano V3](https://github.com/sfzinstruments/SalamanderGrandPiano) | Yamaha C5 | Alexander Holm: 48 kHz, 24-bit, 16 velocity layers every minor third, an AB pair of AKG C414; SFZ by SFZ Instruments | [CC-BY 3.0](https://creativecommons.org/licenses/by/3.0/) | `salamander-dry` |
| [Piano in 162](https://www.ivyaudio.com/Piano-in-162) | Steinway B | Ivy Audio: 44.1 kHz, 24-bit, every key, 5 dynamics, 2 round robins, pedal up and down, close and ambient microphones; SFZ by Marcelo Colina | free for personal and commercial use (no licence text comes with it) | `in162-close` |

The banks are not in the repository, nor are the profiles made from them. Anyone can make them again, or make one
from any other SFZ piano, with the profile builder. It fetches the bank (Salamander automatically; Piano in 162 by
hand, from Ivy Audio's torrent), renders it through the bench, measures it with the forge, and resumes after a stop:

```
.venv\Scripts\python -m pip install -e tools\bench -e tools\forge -e tools\profile
.venv\Scripts\pianoforge-profile doctor
.venv\Scripts\pianoforge-profile build salamander
.venv\Scripts\pianoforge-profile build --sfz "D:\Banks\My Grand.sfz" --state my-grand --license "..."
```

The forge monitor's *New profile...* does the same in a window. **[docs/building-a-profile.md](docs/building-a-profile.md)**
explains the whole method: what the bench renders, what each forge step measures and how, the choices and how to
change them, how to check a profile, times, space and licences. `studies/compare_banks.py` sets the banks' measures
side by side: tuning, inharmonicity, sustain, brightness, dynamics, dampers.

## Forge

```
.venv\Scripts\python -m pip install -e tools\forge
.venv\Scripts\python -m unittest discover -s tools\forge\tests
```

| Command | Output (in the corpus state folder) |
|---|---|
| `forge release-curves` | Damper curves measured from the release takes (`release-curves.json`). |
| `forge analyze` | f0, inharmonicity, stretched tuning, decays per note; first profile (`physics.toml`). |
| `forge modes` | Every partial resolved into its modes, the unison strings and their polarisations: beating and double decay (`modes-v064.json`). |
| `forge soundboard` | The soundboard body: resonances shared by every note, amplitudes per note (`soundboard-v064.json`). Needs `forge modes`. The resonances are measured at velocity 64 and reused for the other velocities. |
| `forge export` | The modal profile played by the engine (`modal-profile.bin`), from the modes and the soundboard of every measured velocity layer, the damper curves and the attack residuals; and each layer's measures for the engine between two layers (section LEVL): the attack's energy as recorded, and each partial's level as it sounds over the sustain. A profile exported before them still plays, with the attack at the overall gain between two layers. |

`forge pipeline` runs every step of a state's profile in order (analyze, modes and soundboard at each layer,
release-curves, release-noise, half-pedal, sympathetic, export), logs to `forge-log.txt` and writes its progress
to `progress.json` in the state's folder:

```
.venv\Scripts\forge pipeline --corpus corpus\reference\noire-dry
.venv\Scripts\forge pipeline --corpus corpus\reference\in162-close --layers 64,32,80,96,127 --skip sympathetic
```

(`--resume` keeps the layers already measured since the last render.) The forge monitor follows every pipeline and
every profile build of a corpus (the steps, the one under way, the time left and the end of the log), and starts
new builds (New profile..., see docs/building-a-profile.md):

```
cmake --build --preset windows-release --target PianoForgeForgeMonitor
build\windows-msvc\tools\forge\monitor\PianoForgeForgeMonitor_artefacts\Release\PianoForgeForgeMonitor.exe corpus
```

The forge's heavy loops have native kernels (`tools/forge/native`, C++, built with the project, or alone:
`cmake -S tools/forge/native -B build/forge-native`), loaded by the Python forge when built; the Python code stays
the reference and the fallback (`PIANOFORGE_FORGE_NATIVE=0`), and the tests check one against the other:

| Kernel | Used by | Python | Native |
|---|---|---|---|
| Variable projection of a partial's modes (Kaufman's Jacobian) | modes | 59 s a bass note | 10 s |
| Sum of damped sinusoids (the modes, the body) | soundboard, export | 16 s a note | 1.3 s |
| Bank of one-pole resonators (the free strings) | sympathetic | 64 s a pedal pair | 4.9 s |
| Three-string unison (coupled strings, closed-form cubic) | export | 88 s a layer | 2.9 s |

With them (and one BLAS thread per worker: the pipeline sets it), a velocity layer's modes take about 3 minutes
instead of half an hour. A few ill-conditioned partials depend on the order of floating-point sums: their modes
change with a multithreaded BLAS, never between the native and the Python code under the same settings.

Every forge command takes `--corpus corpus/reference/<state>` (default: `noire-dry`). A profile calibrated on Noire
stays local, like its corpus, and is never published; one built from a free bank may be, with the bank's credit.

## Licence

PianoForge is free software under the [GNU Affero General Public License](LICENSE), version 3 or (at your option)
any later version (`AGPL-3.0-or-later`): the whole repository and its whole history. You may use, study, change and
pass it on; whoever passes on a changed version, or offers one to others over a network (the web build), gives its
source under the same licence. [NOTICE.md](NOTICE.md) lists the third-party components (JUCE, used under its AGPLv3
option; the VST3, AU, LV2 and ASIO SDKs; PipeWire's and JACK's headers) and the licences of the sample banks.

The engine still takes no GPL or AGPL code from others and no `juce::`: its own licence is a choice, not a
consequence. The bench uses pedalboard (GPL-3.0) as a development tool only; it is never linked into the engine.
A modal profile follows the licence of the bank it was measured from, not this one (see the banks above).

Noire (Native Instruments) served during development only as a local measurement and listening reference: none of
its audio, nor any profile or data set made from it, is in this repository or in the releases (NOTICE.md). Product
and maker names are trademarks of their owners; PianoForge is not affiliated with them.
