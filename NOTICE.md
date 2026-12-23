# Licence and third-party notices

## PianoForge

Copyright © 2026 the PianoForge authors.

PianoForge is free software: you can redistribute it and/or modify it under the terms of the GNU Affero General
Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option)
any later version (SPDX: `AGPL-3.0-or-later`). It is distributed in the hope that it will be useful, but WITHOUT ANY
WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
Affero General Public License for more details: [LICENSE](LICENSE).

This covers the whole repository (the engine, the application, the plugins, the OBS plugin, the web build, the Python
tools, the studies, the build files and the documentation), but for the MIDI library's files (below), and its whole
history: every version is under the same
licence, and the LICENSE file is in every commit from the first one (it was put into each of them on 2026-11-27, when
the licence was chosen; nothing else in them changed).

Each source file names it on its first lines (`SPDX-License-Identifier: AGPL-3.0-or-later`).

## Built into PianoForge

| Component | Where | Licence |
|---|---|---|
| [JUCE](https://juce.com) 9 | the application, the plugins, the forge monitor (fetched at configure time) | AGPLv3, the option used here (or the commercial JUCE licence); the libraries JUCE vendors are listed in its `JUCE.spdx.json` |
| Steinberg VST3 SDK | the VST3 plugin, through JUCE | MIT |
| Apple Audio Unit SDK | the AU plugin on macOS, through JUCE | Apache-2.0 |
| LV2 (and lilv, serd, sord, sratom for the test host) | the LV2 plugin on Linux, through JUCE | ISC |
| Steinberg ASIO SDK 2.3.4 | the Windows application (fetched at configure time) | dual proprietary / GPL-3.0: the GPL-3.0 option, compatible with the AGPL |
| PipeWire 1.0.5 headers | the Linux application (fetched when the system has none) | MIT |
| JACK 1.9.22 headers | the Linux application (fetched when the system has none) | LGPL-2.1-or-later |
| libobs (OBS Studio) | the OBS plugin links against it | GPL-2.0-or-later, used under version 3 |

## Used from the system, not distributed

Loaded at run time when present, never shipped with PianoForge: libpipewire (MIT), PipeWire's or JACK's libjack
(LGPL), ALSA (LGPL), GIO/GLib (LGPL-2.1-or-later, the desktop integration), libsystemd's sd-bus (LGPL-2.1-or-later,
rtkit), LAME's libmp3lame (LGPL, MP3 export), Windows Media Foundation (MP3 export on Windows).

The Python tools install their dependencies from PyPI, each under its own licence; the bench's
[pedalboard](https://github.com/spotify/pedalboard) (GPL-3.0) hosts a VST3 instrument while rendering and is never
part of the engine.

## Sample banks and modal profiles

A modal profile is measured from a sample bank and keeps short excerpts of it (attack and release noises): it is an
adaptation of that bank and follows the bank's licence, not this one. The repository holds no bank and no profile.

- **Salamander Grand Piano V3** by Alexander Holm (SFZ by SFZ Instruments), licensed under
  [CC-BY 3.0](https://creativecommons.org/licenses/by/3.0/). A profile made from it may be published with this credit
  and the mention that it is a set of measures derived from the bank by PianoForge's forge. PianoForge's releases
  carry one (`salamander-grand-v3.modal-profile.bin`, with its credit in the `.json` beside it), under CC-BY 3.0.
- **Piano in 162** by Ivy Audio: no licence text comes with it; a profile made from it stays local unless Ivy Audio
  agrees otherwise. The published Salamander profile's sympathetic resonance takes coupling gains measured on it
  (a few figures per frequency band, no audio): credited with that profile.
- **Noire** (Native Instruments, commercial): during development, renders of a licensed copy were used locally as a
  measurement and listening reference, as a study compares its model with a known instrument. None of its audio, nor
  any profile or data set made from it, is in this repository or in PianoForge's releases: the figures quoted in the
  code and the documents describe what was measured on it, they are not material from it. Any profile PianoForge
  publishes is measured from a free bank (the Salamander Grand Piano).

## The autopilot's engines

`improvisers/` holds PianoForge's own adapters (AGPL-3.0-or-later). The models they run are neither in this repository
nor in PianoForge's packages: who installs one downloads it from its authors, under its licence.

- **Aria** by EleutherAI (Louis Bradshaw and others): model and code under Apache-2.0.
- **RWKV-7 piano** by Hermes Reisner: model under CC BY-NC-SA 4.0 (not for commercial use), code under MIT.
- **musicar-S piano** by Dmytro Hilei: model under CC BY-NC-SA 4.0 (not for commercial use); its code is published
  without a licence, so none of it may be copied here.

## The hand of flesh

`stage/assets/hand.mesh`, the 3D piano's hands of skin, is made by `tools/hand/make_hand.py` from "Hand - Realistic" by Dan
Ulrich, of Blender Studio's *Human Base Meshes* 1.4.1 (https://download.blender.org/demo/asset-bundles/human-base-meshes/),
in the public domain under CC0 1.0 (as its README and the asset itself say).

## The MIDI library

`moods/`: each mood says its author and its licence in its `mood.txt` (CC0-1.0, CC-BY-4.0 or CC-BY-SA-4.0). Those there now are
PianoForge's, CC0-1.0.

`media/midi/piano-midi.de/`: 22 piano pieces by Bernd Krueger (Name: Bernd Krueger, Source: http://www.piano-midi.de),
licensed under the [Creative Commons Attribution-ShareAlike 3.0 Germany License](https://creativecommons.org/licenses/by-sa/3.0/de/deed.en)
(CC BY-SA 3.0 DE), not under the AGPL. They are his files unchanged (only their names in lower case); an adaptation
of them is shared under the same licence. The application (Player > Library > Credits and licence) and the web page
show their credit where they play; `media/midi/library.json` lists them.

## Trademarks

Noire, Kontakt and Native Instruments are trademarks of Native Instruments GmbH; Steinway, Yamaha, Kawai and the other
makers and instruments named are trademarks of their owners. PianoForge is not affiliated with or endorsed by any of
them: they are named only to say what was measured or compared.
