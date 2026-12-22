#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Installs, removes and tries the improvising engines (improvisers/README.md). The application's Autopilot window runs
it; it also works alone, with Python 3.11 or later and nothing else:

    python improvisers/manage.py list
    python improvisers/manage.py install rwkv7-piano
    python improvisers/manage.py try rwkv7-piano --prompt piece.mid --seconds 30 --out more.mid
    python improvisers/manage.py remove rwkv7-piano

An engine is a folder with an improviser.json. What it needs (its model, Python packages) goes to the data folder, never
beside it: models/<id>, environments/<name> (shared by the engines that name the same one) and installed/<id>.json. Each
file is checked against its SHA-256.
"""
import argparse
import contextlib
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import threading
import time
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
IDENT = re.compile(r"[a-z0-9][a-z0-9._-]{0,63}")
TORCH = "torch==2.14.1"
CUDA_INDEX, CPU_INDEX = "https://download.pytorch.org/whl/cu126", "https://download.pytorch.org/whl/cpu"
PROTOCOL = 1


class Problem(Exception):
    pass


def data_folder():
    """Where the application looks too (Improvisers.cpp, dataFolder)."""
    if given := os.environ.get("PIANOFORGE_IMPROVISERS_DATA"):
        return Path(given)
    if sys.platform == "win32":
        base = Path(os.environ.get("LOCALAPPDATA") or Path.home() / "AppData/Local")
    elif sys.platform == "darwin":
        base = Path.home() / "Library/Application Support"
    else:
        given = os.environ.get("XDG_DATA_HOME", "")
        base = Path(given) if os.path.isabs(given) else Path.home() / ".local/share"
    return base / "PianoForge" / "improvisers"


def read_manifest(folder):
    try:
        manifest = json.loads((folder / "improviser.json").read_text(encoding="utf-8"))
    except (OSError, ValueError) as e:
        raise Problem(f"{folder.name}: improviser.json cannot be read ({e})") from e
    if not isinstance(manifest, dict) or not IDENT.fullmatch(str(manifest.get("id", ""))):
        raise Problem(f"{folder.name}: improviser.json has no valid id (a-z, 0-9, '-', '_', '.')")
    if manifest.get("protocol") != PROTOCOL:
        raise Problem(f"{manifest['id']}: made for protocol {manifest.get('protocol')}, this PianoForge speaks {PROTOCOL}")
    if not manifest.get("run") or not all(isinstance(a, str) for a in manifest["run"]):
        raise Problem(f"{manifest['id']}: \"run\" is missing")
    manifest["folder"] = folder
    return manifest


def engines(data):
    """Every engine by id: the user's own folders (<data>/engines) before PianoForge's, so that one may replace another."""
    found, problems = {}, []
    for root in (data / "engines", HERE):
        for file in sorted(root.glob("*/improviser.json")):
            try:
                manifest = read_manifest(file.parent)
                found.setdefault(manifest["id"], manifest)
            except Problem as e:
                problems.append(str(e))
    return found, problems


def inside(root, relative):
    path = (root / relative).resolve()
    if Path(relative).is_absolute() or not path.is_relative_to(root.resolve()) or path == root.resolve():
        raise Problem(f"unsafe path in improviser.json: {relative}")
    return path


def state_file(data, ident):
    return data / "installed" / f"{ident}.json"


def installed(data, manifest):
    """What `install` wrote, or None when there is nothing or it was for another version of the engine's needs."""
    try:
        state = json.loads(state_file(data, manifest["id"]).read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None
    return state if state.get("install") == manifest.get("install") else None


def environment_python(folder):
    return folder / ("Scripts/python.exe" if sys.platform == "win32" else "bin/python")


class Teller:
    """Progress for a person, or a JSON line each for the application."""

    def __init__(self, as_json):
        self.as_json, self.last = as_json, 0.0

    def __call__(self, text, progress=None, force=True):
        now = time.monotonic()
        if not force and now - self.last < 0.5:
            return
        self.last = now
        if self.as_json:
            print(json.dumps({"type": "progress", "text": text, "progress": progress}), flush=True)
        else:
            print(text + (f"  {100 * progress:.0f} %" if progress is not None else ""), flush=True)


def digest(path):
    with open(path, "rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def fetch(entry, target, reuse, tell):
    """One file of the engine: the one already there, one found in a `reuse` folder (same SHA-256), or downloaded."""
    wanted, name = entry["sha256"].lower(), entry["path"]
    if target.is_file() and digest(target) == wanted:
        return
    target.parent.mkdir(parents=True, exist_ok=True)
    size = entry.get("size")
    for root in reuse:
        for candidate in sorted(Path(root).rglob("*" + target.suffix)):
            if candidate.is_file() and (size is None or candidate.stat().st_size == size) and digest(candidate) == wanted:
                tell(f"{name}: found in {candidate}")
                target.unlink(missing_ok=True)
                try:
                    os.link(candidate, target)
                except OSError:
                    shutil.copyfile(candidate, target)
                return
    if not entry["url"].startswith("https://"):
        raise Problem(f"{name}: not an https address")
    part = target.with_name(target.name + ".part")
    request = urllib.request.Request(entry["url"], headers={"User-Agent": "PianoForge"})
    got, sha = 0, hashlib.sha256()
    with urllib.request.urlopen(request, timeout=60) as source, open(part, "wb") as out:
        total = int(source.headers.get("Content-Length") or size or 0)
        while block := source.read(1 << 20):
            out.write(block)
            sha.update(block)
            got += len(block)
            tell(f"Downloading {name}: {got / 1e6:.0f} MB" + (f" of {total / 1e6:.0f}" if total else ""),
                 got / total if total else None, force=False)
    if sha.hexdigest() != wanted:
        part.unlink()
        raise Problem(f"{name}: what was downloaded is not the file expected (its SHA-256 differs); nothing kept")
    os.replace(part, target)


def pip(python, arguments, tell, what):
    tell(what)
    done = subprocess.run([python, "-m", "pip", "install", "--no-input", "--disable-pip-version-check", *arguments],
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace")
    if done.returncode != 0:
        raise Problem("pip: " + " ".join(done.stdout.strip().splitlines()[-3:])[-600:])


def install(data, manifest, reuse, tell):
    needs, ident = manifest.get("install"), manifest["id"]
    if not needs:
        tell(f"{manifest['name']}: nothing to install")
        return
    nvidia = shutil.which("nvidia-smi") is not None
    if manifest.get("needs") == "cuda" and not nvidia:
        raise Problem(f"{manifest['name']} needs an NVIDIA graphics card, and none was found")
    files = needs.get("files", [])
    models = data / "models" / ident
    wanted = sum(f.get("size", 0) for f in files if not (models / f["path"]).is_file())
    state = {"install": needs, "python": sys.executable, "files": str(models)}
    data.mkdir(parents=True, exist_ok=True)
    name = needs.get("environment")
    if name:
        if not IDENT.fullmatch(name):
            raise Problem(f"unsafe environment name: {name}")
        folder = data / "environments" / name
        python = environment_python(folder)
        wanted += 0 if python.exists() else 7e9 if nvidia else 1.5e9
    if (free := shutil.disk_usage(data).free) < wanted * 1.1:
        raise Problem(f"not enough room on the disk: {wanted / 1e9:.1f} GB needed, {free / 1e9:.1f} GB free")
    if name:
        if not python.exists():
            tell("Making a Python environment")
            subprocess.run([sys.executable, "-m", "venv", folder], check=True, stdout=sys.stderr)
        packages = list(needs.get("packages", []))
        if "{torch}" in packages:
            packages.remove("{torch}")
            index = [] if sys.platform == "darwin" else ["--index-url", CUDA_INDEX if nvidia else CPU_INDEX]
            pip(python, [*index, TORCH], tell, "PyTorch" + (" for the graphics card (some 3 GB)" if nvidia and index else "") + ": this may take several minutes")
        if packages:
            pip(python, packages, tell, "Packages: " + ", ".join(packages))
        for package in needs.get("packages_alone", []):  # without what they ask for: listed above instead
            pip(python, ["--no-deps", package], tell, "Package: " + "/".join(package.split("/")[3:5]))
        state["python"], state["environment"] = str(python), name
    for entry in files:
        fetch(entry, inside(models, entry["path"]), reuse, tell)
    target = state_file(data, ident)
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(json.dumps(state, indent=1), encoding="utf-8")
    tell(f"{manifest['name']} is installed", 1.0)


def remove(data, ident, tell):
    """What was installed for the engine, and the environment when no other engine uses it. The engine's own folder
    stays: it holds what it is made of."""
    file = state_file(data, ident)
    try:
        state = json.loads(file.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        state = {}
    models = inside(data / "models", ident)
    if models.is_dir():
        shutil.rmtree(models)
    file.unlink(missing_ok=True)
    name = state.get("environment")
    if name and IDENT.fullmatch(name):
        others = [json.loads(f.read_text(encoding="utf-8")).get("environment") for f in (data / "installed").glob("*.json")]
        folder = data / "environments" / name
        if name not in others and folder.is_dir():
            tell("Removing the Python environment no engine uses any more")
            shutil.rmtree(folder)
    tell(f"{ident} is removed", 1.0)


def command(data, manifest):
    state = installed(data, manifest)
    if manifest.get("install") and state is None:
        raise Problem(f"{manifest['name']} is not installed: python improvisers/manage.py install {manifest['id']}")
    values = {"{python}": (state or {}).get("python", sys.executable), "{here}": str(manifest["folder"]), "{files}": (state or {}).get("files", "")}
    out = []
    for argument in manifest["run"]:
        for name, value in values.items():
            argument = argument.replace(name, value)
        out.append(argument)
    return out


def read_midi(path, seconds):
    """The notes and pedals of a MIDI file's first `seconds` (0: all), as a start message holds them."""
    data, at = Path(path).read_bytes(), 14
    tpq, events, tempi = int.from_bytes(data[12:14]), [], [(0, 500000)]
    while at < len(data):
        end = at + 8 + int.from_bytes(data[at + 4:at + 8])
        i, tick, status = at + 8, 0, 0

        def number():
            nonlocal i
            n = 0
            while True:
                b, i = data[i], i + 1
                n = n << 7 | b & 127
                if b < 128:
                    return n
        while i < end:
            tick += number()
            if data[i] >= 128:
                status, i = data[i], i + 1
            if status in (0xFF, 0xF0, 0xF7):
                kind = data[i] if status == 0xFF else None
                i += kind is not None
                n = number()
                if kind == 0x51:
                    tempi.append((tick, int.from_bytes(data[i:i + n])))
                i += n
            else:
                n = 1 if status & 0xF0 in (0xC0, 0xD0) else 2
                events.append((tick, status & 0xF0, *data[i:i + n], *([0] * (2 - n))))
                i += n
        at = end
    tempi.sort()

    def when(tick):
        t = 0.0
        for k, (begin, tempo) in enumerate(tempi):
            stop = min(tick, tempi[k + 1][0]) if k + 1 < len(tempi) else tick
            if stop > begin:
                t += (stop - begin) * tempo / 1e6 / tpq
        return t
    notes, pedals, down = [], [], {}
    for tick, kind, a, b in sorted(events, key=lambda e: (e[0], e[1] == 0x90 and e[3] > 0)):
        t = when(tick)
        if kind in (0x80, 0x90) and a in down:
            begin, v = down.pop(a)
            notes.append((begin, t - begin, a, v))
        if kind == 0x90 and b > 0:
            down[a] = (t, b)
        elif kind == 0xB0 and a == 64:
            pedals.append((t, b))
    length = seconds or max((t + d for t, d, *_ in notes), default=0.0)
    return ([(t, min(d, length - t), k, v) for t, d, k, v in sorted(notes) if t < length], [p for p in pedals if p[0] < length], length)


def attempt(data, manifest, options):
    """Runs an engine as the application does, as fast as it goes: some seconds of music, counted, timed, written."""
    notes, pedals, length = read_midi(options.prompt, options.prompt_seconds) if options.prompt else ([], [], 0.0)
    environment = dict(os.environ, PYTHONPATH=str(HERE / "lib"), PYTHONUNBUFFERED="1", PYTHONUTF8="1")
    process = subprocess.Popen(command(data, manifest), stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True,
                               encoding="utf-8", env=environment, stderr=None if options.verbose else subprocess.DEVNULL)

    def say(**message):
        process.stdin.write(json.dumps(message) + "\n")
        process.stdin.flush()
    controls = {k: getattr(options, k) for k in ("density", "loudness", "variety")}
    watchdog = threading.Timer(options.timeout, process.kill)
    watchdog.start()
    began, made, held, written, finishing, first, trouble, ended = time.monotonic(), [], [], 0.0, None, None, None, False
    try:
        for line in process.stdout:
            message = json.loads(line)
            kind = message["type"]
            if kind == "ready":
                print(f"{manifest['name']}: ready in {time.monotonic() - began:.1f} s", flush=True)
                began = time.monotonic()
                say(type="start", notes=notes, pedals=pedals, length=length, seed=options.seed, controls=controls, ahead=options.seconds)
            elif kind == "status":
                print(message["text"], flush=True)
            elif kind == "error":
                trouble = message["text"]
            elif kind == "note":
                first = first or time.monotonic() - began
                if message["t"] < written - 0.011:
                    trouble = f"a note at {message['t']} s after saying all was written up to {written} s"
                made.append((message["t"], message["d"], message["k"], message["v"]))
            elif kind == "pedal":
                held.append((message["t"], message["v"]))
            elif kind == "written":
                written = max(written, message["t"])
                if written >= options.seconds and finishing is None:
                    finishing = time.monotonic() - began
                    say(type="finish" if manifest.get("ending") else "stop")
            elif kind == "end":
                ended = True
                say(type="quit")
                break
        process.wait(20)
    finally:
        watchdog.cancel()
        process.kill()
        process.stdout.close()
        with contextlib.suppress(OSError):
            process.stdin.close()
    if trouble or not ended:
        raise Problem(f"{manifest['name']}: {trouble or 'stopped before the end (try --verbose)'}")
    seconds = finishing or time.monotonic() - began
    last = max((t for t, *_ in made), default=0.0)
    print(f"{len(made)} notes over {last:.1f} s ({len(made) / max(last, 1e-9):.1f} per second), {len(held)} pedal moves; the first after "
          f"{first or 0:.1f} s; {min(written, options.seconds) / seconds:.1f} s of music per second of work", flush=True)
    if options.out:
        sys.path.insert(0, str(HERE / "lib"))
        from pianoforge_improviser import write_midi
        write_midi(options.out, [*notes, *((t + length, d, k, v) for t, d, k, v in made)],
                   [*pedals, *([(length, 0)] if pedals else []), *((t + length, v) for t, v in held)])
        print(f"written to {options.out}: the new music starts at {length:.1f} s")
    return made


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--data", type=Path, default=data_folder(), help="the data folder (default: the application's)")
    parser.add_argument("--json", action="store_true", help="progress as JSON lines")
    actions = parser.add_subparsers(dest="action", required=True)
    actions.add_parser("list")
    for name in ("install", "remove", "try"):
        actions.add_parser(name).add_argument("id")
    actions.choices["install"].add_argument("--reuse", action="append", default=[], help="a folder that may already hold the files")
    t = actions.choices["try"]
    t.add_argument("--prompt", help="a MIDI file to continue")
    t.add_argument("--prompt-seconds", type=float, default=0.0, help="its first seconds only")
    t.add_argument("--seconds", type=float, default=30.0)
    t.add_argument("--seed", type=int, default=1)
    t.add_argument("--timeout", type=float, default=300.0)
    t.add_argument("--out", help="the prompt and what follows, as a MIDI file")
    t.add_argument("--verbose", action="store_true", help="the engine's own messages")
    for name in ("density", "loudness", "variety"):
        t.add_argument(f"--{name}", type=float, default=0.5)
    options = parser.parse_args()
    tell = Teller(options.json)
    try:
        found, problems = engines(options.data)
        if options.action == "list":
            for m in found.values():
                state = "ready" if not m.get("install") else "installed" if installed(options.data, m) else "not installed"
                print(f"{m['id']:16} {state:14} {m['name']}: {m['license']['name']}")
            for p in problems:
                print("!", p)
            return 0
        if options.action == "remove":
            if not IDENT.fullmatch(options.id):
                raise Problem(f"not an engine's id: {options.id}")
            remove(options.data, options.id, tell)
            return 0
        if options.id not in found:
            raise Problem(f"no engine {options.id}: there are {', '.join(found)}")
        if options.action == "install":
            install(options.data, found[options.id], options.reuse, tell)
        else:
            attempt(options.data, found[options.id], options)
        return 0
    except (Problem, OSError, subprocess.SubprocessError) as e:
        if options.json:
            print(json.dumps({"type": "error", "text": str(e)}), flush=True)
        else:
            print(f"Error: {e}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
