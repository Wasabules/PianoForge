#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""What a release of PianoForge is made of: one table, which the checks and the notes both come from.

  release.py files <version>                          the names expected, one a line
  release.py check <folder> <version> [--rehearsal]   every file is there, none too many, and none holds what may not be given
                                                      (a rehearsal, on a pull request, has not fetched the piano)
  release.py notes <version> [--since <tag>]          the draft's text: the downloads, then what changed, by area, from the commits
  release.py sums <folder>                            SHA256SUMS, in that folder

Standard library only. The names matter to the application: Help > Check for updates (app/src/UpdateChecker.cpp) takes the first file
whose name ends as its system's package does, so that no two may end alike.
"""

from __future__ import annotations

import argparse
import hashlib
import re
import subprocess
import sys
import tarfile
import zipfile
from pathlib import Path

REPOSITORY = "https://github.com/Wasabules/PianoForge"
PAGE = "https://geoffrey-lecoq.fr/PianoForge/"

# (name, the part of the table, what it is)
FILES = [
    ("PianoForge-{v}-setup.exe", "Windows 10 and 11", "**The installer**: the application, the VST3 plugin, the OBS plugin"),
    ("PianoForge-{v}-windows-x64.zip", "Windows 10 and 11", "Nothing to install: unpack and open. The VST3 plugin beside it"),
    ("PianoForge-{v}-OBS-plugin-windows-x64.zip", "Windows 10 and 11", "The OBS Studio plugin alone"),
    ("PianoForge-{v}-macOS-arm64.dmg", "macOS 11 and later", "**Apple silicon** (M1 and later): the application, VST3 and AU"),
    ("PianoForge-{v}-macOS-x86_64.dmg", "macOS 11 and later", "**Intel** (2013 and later): the same"),
    ("pianoforge_{v}_amd64.deb", "Linux, a PC", "**Ubuntu 24.04 and later, Debian 13**: the application, VST3 and LV2"),
    ("pianoforge-{v}-1.x86_64.rpm", "Linux, a PC", "**Fedora 40 and later**: the same"),
    ("PianoForge-{v}-x86_64.AppImage", "Linux, a PC", "**Any other**: the application in one file, to make executable and open"),
    ("PianoForge-{v}-linux-x86_64.tar.gz", "Linux, a PC", "Any other: the application, VST3 and LV2 in a folder"),
    ("PianoForge-{v}-OBS-plugin-linux-x86_64.tar.gz", "Linux, a PC", "The OBS Studio plugin (30.0 and later, Flathub's too): `./install.sh`"),
    ("pianoforge_{v}_arm64.deb", "Linux, 64-bit ARM", "Ubuntu 24.04 and later, Debian 13"),
    ("pianoforge-{v}-1.aarch64.rpm", "Linux, 64-bit ARM", "Fedora 40 and later"),
    ("PianoForge-{v}-aarch64.AppImage", "Linux, 64-bit ARM", "Any other, in one file"),
    ("PianoForge-{v}-linux-aarch64.tar.gz", "Linux, 64-bit ARM", "Any other, in a folder"),
    ("PianoForge-{v}-OBS-plugin-linux-aarch64.tar.gz", "Linux, 64-bit ARM", "The OBS Studio plugin"),
    ("PianoForge-{v}-web.zip", "Anywhere", "The browser version, to serve from a computer or a site of one's own"),
]
# The piano: a profile measured from a free bank, the same from one release to the next, copied from the one it was first given with.
# (Never one made from a commercial bank: NOTICE.md.)
PIANO = {
    "salamander-grand-v3.modal-profile.bin": "91ed090a14fbf0a213154d63e92a592309ad41cb48c7c26cd720c3dfa1803d3f",
    "salamander-grand-v3.modal-profile.json": "bca733cd5cd16987ff712ef8a39a66a0d116296431fba8396448265b02f8ef4d",
}
PIANO_RELEASE = "v0.1.0"
# What the application's update check looks for: each must end one name only.
SOUGHT = ["-setup.exe", "_amd64.deb", "_arm64.deb", "-x86_64.AppImage", "-aarch64.AppImage", "-macOS-arm64.dmg", "-macOS-x86_64.dmg"]
LARGEST = 60 * 1024 * 1024  # bytes: a package has no profile (64 MB) nor a corpus in it
FORBIDDEN = re.compile(r"corpus|modal-profile|\.(flac|wav|nki|nkx|sfz)$", re.IGNORECASE)

# The subjects of the commits, "Area: what changed": the notes' headings, and the areas that go under each.
HEADINGS = [
    ("The 3D piano", {"Stage", "3D piano", "Moods"}),
    ("The piano and its sound", {"Engine", "Sympathetic", "Room", "Tone", "Lab", "Forge", "Profile builder", "Bench"}),
    ("The application", {"App", "Player", "Autopilot", "MIDI library", "Linux", "Settings", "Installer"}),
    ("The plugins and OBS", {"Plugin", "OBS plugin", "OBS keyboard", "OBS"}),
    ("In the browser", {"Web"}),
]
INSIDE = {"docs", "CI", "Studies", "Stage test", "Tests", "Release"}  # of no interest to who plays


def names(version: str) -> list[str]:
    return [name.format(v=version) for name, _, _ in FILES]


def sha256(path: Path) -> str:
    total = hashlib.sha256()
    with path.open("rb") as f:
        while piece := f.read(1 << 20):
            total.update(piece)
    return total.hexdigest()


def held(path: Path) -> list[str]:
    """The files an archive holds; none for what the standard library does not open."""
    if path.name.endswith(".zip"):
        with zipfile.ZipFile(path) as z:
            return z.namelist()
    if path.name.endswith(".tar.gz"):
        with tarfile.open(path) as t:
            return t.getnames()
    return []


def check(folder: Path, version: str, rehearsal: bool = False) -> list[str]:
    """What is wrong with a release's files; nothing when they can be given."""
    wrong = []
    there = {p.name: p for p in folder.iterdir() if p.is_file() and p.name != "SHA256SUMS"}
    expected = names(version) + ([] if rehearsal else list(PIANO))
    wrong += [f"missing: {name}" for name in expected if name not in there]
    wrong += [f"not expected: {name}" for name in sorted(there) if name not in expected]
    for end in SOUGHT:
        found = [name for name in there if name.endswith(end)]
        if len(found) > 1:
            wrong.append(f"the update check would hesitate between {' and '.join(sorted(found))}")
    for name, path in sorted(there.items()):
        size = path.stat().st_size
        if name in PIANO:
            if sha256(path) != PIANO[name]:
                wrong.append(f"{name} is not the piano that was first given")
            continue
        if size < 20_000:
            wrong.append(f"{name}: {size} bytes only")
        if size > LARGEST:
            wrong.append(f"{name}: {size} bytes, does it hold what it should not?")
        try:
            wrong += [f"{name} holds {inside}" for inside in held(path) if FORBIDDEN.search(inside)]
        except (OSError, zipfile.BadZipFile, tarfile.TarError) as error:
            wrong.append(f"{name} cannot be opened: {error}")
    return wrong


def by_area(subjects: list[str]) -> str:
    """The commits' subjects, under the notes' headings, in the order they came."""
    under: dict[str, list[str]] = {}
    for subject in subjects:
        area, colon, what = subject.partition(": ")
        if not colon or subject.startswith("Merge "):
            area, what = "", subject
        if subject.startswith("Merge ") or area in INSIDE:
            continue
        first = area.split(",")[0].strip()
        heading = next((h for h, areas in HEADINGS if first in areas), "Also")
        if re.search(r"\btests?\b", what):
            continue
        what = what[:1].upper() + what[1:]
        if what not in under.setdefault(heading, []):
            under[heading].append(what)
    order = [h for h, _ in HEADINGS] + ["Also"]
    return "\n".join(f"### {h}\n\n" + "\n".join(f"- {w}" for w in under[h]) + "\n" for h in order if h in under)


def notes(version: str, subjects: list[str], since: str | None) -> str:
    at = f"{REPOSITORY}/releases/download/v{version}"
    rows, part = [], None
    for name, system, what in FILES:
        name = name.format(v=version)
        rows.append(f"| {system if system != part else ''} | [`{name}`]({at}/{name}) | {what} |")
        part = system
    rows.append(f"| **The piano** | [`{next(iter(PIANO))}`]({at}/{next(iter(PIANO))}) | What PianoForge plays, 64 MB: see below |")
    changes = by_area(subjects)
    compared = f"\n[Every change since {since}]({REPOSITORY}/compare/{since}...v{version})\n" if since else ""
    return f"""<!-- A draft: say in two or three sentences what this version brings, and look through "What changed". -->

## Downloads

| For | File | |
|---|---|---|
{chr(10).join(rows)}

**First time?** Install PianoForge, download [`{next(iter(PIANO))}`]({at}/{next(iter(PIANO))}), then *Engine > Profile B...* and
choose it: it plays at once. Or play [in the browser]({PAGE}), with nothing to install.

## What changed

{changes or "(nothing said by the commits)"}{compared}
## To know

- **Not signed**: the first time, Windows says so (*More info*, then *Run anyway*), and macOS refuses (*System Settings > Privacy &
  Security*, then *Open Anyway*).
- **macOS and Linux on ARM**: built, tested, installed and started by GitHub's machines, but not played on by us, who have none. Say
  [how it goes]({REPOSITORY}/issues).
- **Videos** need FFmpeg, free, which *Player > Make a video* says how to install.
- **Updates**: *Help > Check for updates*.
- **Where these files come from**: they were built from this repository by its public workflow. `gh attestation verify <file> --repo
  Wasabules/PianoForge` proves it, and `SHA256SUMS` has every file's SHA-256.
- **The piano's credit**: measured by PianoForge from the
  [Salamander Grand Piano V3](https://github.com/sfzinstruments/SalamanderGrandPiano) by Alexander Holm (SFZ by SFZ Instruments),
  [CC-BY 3.0](https://creativecommons.org/licenses/by/3.0/); this profile is an adaptation of it under the same licence. Its sympathetic
  resonance takes a few coupling gains measured on Ivy Audio's Piano in 162.

PianoForge is free software under the GNU AGPL, version 3 or later; `NOTICE.md` lists the third-party components.
"""


def git(*words: str) -> str:
    return subprocess.run(["git", *words], capture_output=True, text=True, check=True).stdout


def last_tag(version: str) -> str | None:
    """The release before this one."""
    tags = [t for t in git("tag", "--list", "v*", "--sort=-v:refname", "--merged", "HEAD").split() if t != f"v{version}"]
    return tags[0] if tags else None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    does = parser.add_subparsers(dest="does", required=True)
    does.add_parser("files").add_argument("version")
    checks = does.add_parser("check")
    checks.add_argument("folder", type=Path)
    checks.add_argument("version")
    checks.add_argument("--rehearsal", action="store_true")
    text = does.add_parser("notes")
    text.add_argument("version")
    text.add_argument("--since")
    does.add_parser("sums").add_argument("folder", type=Path)
    asked = parser.parse_args()

    if asked.does == "files":
        print("\n".join(names(asked.version)))
    elif asked.does == "check":
        wrong = check(asked.folder, asked.version, asked.rehearsal)
        for line in wrong:
            print(f"::error::{line}")
        print(f"{len(names(asked.version))} files expected, {len(wrong)} thing(s) wrong")
        return 1 if wrong else 0
    elif asked.does == "notes":
        since = asked.since or last_tag(asked.version)
        subjects = git("log", "--reverse", "--format=%s", *([f"{since}..HEAD"] if since else [])).splitlines()
        print(notes(asked.version, subjects, since))
    elif asked.does == "sums":
        files = sorted(p for p in asked.folder.iterdir() if p.is_file() and p.name != "SHA256SUMS")
        (asked.folder / "SHA256SUMS").write_text("".join(f"{sha256(p)}  {p.name}\n" for p in files), encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
