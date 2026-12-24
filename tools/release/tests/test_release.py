# SPDX-License-Identifier: AGPL-3.0-or-later

import io
import sys
import tarfile
import tempfile
import unittest
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import release  # noqa: E402

VERSION = "1.2.3"
FILLING = bytes(range(256)) * 100


def archive(path: Path, names: list[str]) -> None:
    if path.name.endswith(".zip"):
        with zipfile.ZipFile(path, "w") as z:
            for name in names:
                z.writestr(name, FILLING)
    elif path.name.endswith(".tar.gz"):
        with tarfile.open(path, "w:gz", compresslevel=0) as t:
            for name in names:
                info = tarfile.TarInfo(name)
                info.size = len(FILLING)
                t.addfile(info, io.BytesIO(FILLING))
    else:
        path.write_bytes(FILLING)


class Files(unittest.TestCase):
    def setUp(self):
        kept = tempfile.TemporaryDirectory()
        self.addCleanup(kept.cleanup)
        self.folder = Path(kept.name)
        for name in release.names(VERSION):
            archive(self.folder / name, ["PianoForge/readme.txt"])

    def wrong(self, rehearsal=True):
        return release.check(self.folder, VERSION, rehearsal)

    def test_whole(self):
        self.assertEqual(self.wrong(), [])

    def test_one_is_missing(self):
        (self.folder / f"PianoForge-{VERSION}-macOS-arm64.dmg").unlink()
        self.assertEqual(self.wrong(), [f"missing: PianoForge-{VERSION}-macOS-arm64.dmg"])

    def test_the_piano_is_asked_for_and_checked(self):
        self.assertEqual(len(self.wrong(rehearsal=False)), 2)
        for name in release.PIANO:
            (self.folder / name).write_bytes(b"another piano")
        self.assertEqual(len([w for w in self.wrong(rehearsal=False) if "not the piano" in w]), 2)

    def test_a_package_of_another_version(self):
        archive(self.folder / "pianoforge_1.2.2_amd64.deb", [])
        self.assertTrue(any("not expected" in w for w in self.wrong()))
        self.assertTrue(any("hesitate" in w for w in self.wrong()))

    def test_what_may_not_be_given(self):
        for name, held in ((f"PianoForge-{VERSION}-windows-x64.zip", "PianoForge/modal-profile.bin"), (f"PianoForge-{VERSION}-linux-x86_64.tar.gz", "share/corpus/060.flac")):
            archive(self.folder / name, ["PianoForge/readme.txt", held])
            self.assertTrue(any(w == f"{name} holds {held}" for w in self.wrong()), name)
            archive(self.folder / name, ["PianoForge/readme.txt"])

    def test_an_archive_that_does_not_open(self):
        (self.folder / f"PianoForge-{VERSION}-web.zip").write_bytes(FILLING)
        self.assertTrue(any("cannot be opened" in w for w in self.wrong()))


class Names(unittest.TestCase):
    def test_the_update_check_finds_one_of_each(self):
        for end in release.SOUGHT:
            self.assertEqual(len([n for n in release.names(VERSION) if n.endswith(end)]), 1, end)

    def test_what_the_application_looks_for_is_what_there_is(self):
        text = (Path(__file__).resolve().parents[3] / "app/src/UpdateChecker.cpp").read_text(encoding="utf-8")
        for end in release.SOUGHT:
            self.assertIn(f'"{end}"', text)


class Notes(unittest.TestCase):
    def test_by_area(self):
        text = release.by_area(["Stage: fire", "App: a window", "docs: a word", "Merge pull request #1", "Room: a wall", "Nothing said of where",
                                "Stage: the films' test is lighter", "Stage: fire"])
        self.assertEqual(text.count("### "), 4)
        self.assertLess(text.index("The 3D piano"), text.index("The piano and its sound"))
        self.assertEqual(text.count("- Fire"), 1)
        self.assertIn("### Also\n\n- Nothing said of where", text)
        self.assertNotIn("A word", text)
        self.assertNotIn("Merge", text)
        self.assertNotIn("lighter", text)

    def test_every_file_is_told_of(self):
        text = release.notes(VERSION, ["Stage: fire"], "v1.2.2")
        for name in [*release.names(VERSION), "salamander-grand-v3.modal-profile.bin"]:
            self.assertIn(f"/releases/download/v{VERSION}/{name})", text)
        self.assertIn("compare/v1.2.2...v1.2.3", text)


if __name__ == "__main__":
    unittest.main()
