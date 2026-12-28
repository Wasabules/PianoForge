<!-- SPDX-License-Identifier: AGPL-3.0-or-later -->
# Improvising engines

*Player > Autopilot* (Ctrl+I) has an engine improvise on the piano, from what was just played, from a MIDI file or from
nothing. The engines are not part of the application. Each one is a folder that says what it is and how to run it.
PianoForge lists the folders it finds, so an engine is added, replaced or removed without a change to PianoForge.

| Engine | What it is | Follows | Needs | Licence of the model |
|---|---|---|---|---|
| `aria` | 659 M parameters, trained on 60 000 h of piano; it needs a start | variety | an NVIDIA card, 3 GB free on it; 2.6 GB to download | Apache-2.0 |
| `musicar-piano` | musicAR-S, 108 M parameters, the fastest on a graphics card; no ending of its own | notes, loudness, variety | 0.2 GB to download | CC BY-NC-SA 4.0: not for commercial use |
| `musicar-large` | musicAR-L, 464 M parameters, the same author's: closer to how a piano piece goes on | notes, loudness, variety | an NVIDIA card, 2 GB free on it; 0.9 GB to download | CC BY-NC-SA 4.0: not for commercial use |
| `rwkv7-piano` | 93 M parameters, follows its settings closely, runs on the processor | notes, loudness, variety | 0.4 GB to download | CC BY-NC-SA 4.0: not for commercial use |
| `broken-chords` | a few rules, no model; the example to copy | notes, loudness, variety | nothing | AGPL-3.0-or-later |

The four models also need PyTorch, which they share: some 3 GB to download with an NVIDIA card, much less without. Only
the adapters are in this repository. The models and their code come from their authors, when someone installs them.

## Installing, trying, removing

The window does it, or the command line does (Python 3.11 or later, nothing else):

```
python improvisers/manage.py list
python improvisers/manage.py install rwkv7-piano            # --reuse FOLDER: take files already there
python improvisers/manage.py try rwkv7-piano --prompt piece.mid --prompt-seconds 25 --out more.mid
python improvisers/manage.py remove rwkv7-piano
```

What is installed goes to the data folder: `~/.local/share/PianoForge/improvisers` on Linux,
`%LOCALAPPDATA%\PianoForge\improvisers` on Windows, `~/Library/Application Support/PianoForge/improvisers` on macOS
(`PIANOFORGE_IMPROVISERS_DATA` names another). An engine's messages are in `engine.log` there, the installer's in
`install.log`.

## Adding an engine

Put its folder in `engines/` in the data folder (*Engines folder* in the window), then *Refresh*. Taking the folder out
removes it. An engine there with the id of one of PianoForge's stands in for it. An engine is a program that runs with
your rights: add those you trust.

The shortest way is to copy `broken-chords/`, change its id and its name, and write another `play()`.

### improviser.json

```json
{
  "protocol": 1,
  "id": "my-engine",
  "name": "My engine",
  "description": "One or two sentences, shown in the window.",
  "author": "...", "homepage": "https://...",
  "license": { "name": "MIT", "url": "https://...", "commercial": true },
  "run": ["{python}", "{here}/engine.py", "{files}"],
  "start": "optional",
  "controls": ["density", "loudness", "variety"],
  "ending": true,
  "install": {
    "environment": "torch",
    "packages": ["{torch}", "numpy"],
    "packages_alone": ["https://github.com/.../archive/<commit>.zip"],
    "files": [{ "path": "model.safetensors", "size": 123, "sha256": "...", "url": "https://..." }]
  }
}
```

- `run`: the command. `{here}` is the engine's folder, `{files}` where its files were installed, `{python}` its
  environment's Python (the system's, without an environment). It may be any program, in any language.
- `start`: `required` when the engine only continues something.
- `controls`: the settings it follows; the window greys out the others. `ending`: it can bring a piece to its end.
- `needs`: `"cuda"` when it cannot do without an NVIDIA card.
- `install` (none: nothing to install): the Python environment, shared by the engines that name the same one; its
  packages (`{torch}`: the PyTorch that suits the computer; `packages_alone`: installed without what they depend on);
  and the files, each checked against its SHA-256. Give addresses whose content does not change (a commit, a release).

### The protocol

Lines of JSON: PianoForge writes to the engine's standard input, the engine to its standard output. Its error output
goes to the log. `lib/pianoforge_improviser.py` does all this for an engine in Python. Times are in seconds.

PianoForge says:

| Message | |
|---|---|
| `{"type":"start","piece":3,"notes":[[t,duration,key,velocity],...],"pedals":[[t,value],...],"length":24.8,"seed":1,"ahead":8,"controls":{"density":0.5,"loudness":0.5,"variety":0.5}}` | Play. The notes to go on from run from 0 to `length`; the new music's times start at 0 there. The controls go from 0 to 1. |
| `{"type":"position","t":12.4}` | What is heard now. Do not write more than `ahead` past it: the settings would be followed late. |
| `{"type":"set","controls":{...}}` | The settings changed. |
| `{"type":"finish"}` | Bring the piece to its end (sent when `ending` is true). |
| `{"type":"stop"}` | Drop the piece. |
| `{"type":"quit"}`, or the input closed | End the program. |

The engine says:

| Message | |
|---|---|
| `{"type":"status","text":"Loading the model..."}` | Shown in the window. |
| `{"type":"ready","protocol":1}` | Loaded. A start may come before it. |
| `{"type":"begin","piece":3}` | What follows belongs to that start. |
| `{"type":"note","t":0.5,"d":1.2,"k":60,"v":70}` | A note, its duration included. In any order, but not before what was declared written. |
| `{"type":"pedal","t":0.5,"v":100}` | The sustain pedal, 0 to 127. |
| `{"type":"written","t":4.0}` | Nothing more will come before 4.0: PianoForge may play up to there. |
| `{"type":"end"}` | The piece is over, or was dropped. |
| `{"type":"error","text":"..."}` | Shown in the window. |

PianoForge starts to play once 2 s are written. When the engine falls behind, the piano waits and rings on, for longer
each time it happens; the sound itself never depends on the engine, which is a program of its own at a lower priority.
