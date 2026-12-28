# SPDX-License-Identifier: AGPL-3.0-or-later
"""The engines' descriptions, their installer and the protocol, without downloading anything:
    python -m unittest discover -s improvisers/tests"""
import contextlib
import hashlib
import io
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(HERE), str(HERE / "lib")]
import manage  # noqa: E402
from pianoforge_improviser import Session, Start, excerpt, write_midi  # noqa: E402

QUIET = lambda *a, **k: None  # noqa: E731


class Descriptions(unittest.TestCase):
    def test_every_engine_is_described_and_pinned(self):
        with tempfile.TemporaryDirectory() as data:
            found, problems = manage.engines(Path(data))
        self.assertEqual(problems, [])
        self.assertLessEqual({"aria", "broken-chords", "musicar-large", "musicar-piano", "rwkv7-piano"}, set(found))
        for m in found.values():
            self.assertEqual(m["id"], m["folder"].name)
            self.assertTrue(m["license"]["name"])
            self.assertIn(m["start"], ("optional", "required"))
            self.assertLessEqual(set(m["controls"]), {"density", "loudness", "variety"})
            for f in m.get("install", {}).get("files", []):
                self.assertRegex(f["sha256"], r"^[0-9a-f]{64}$")
                self.assertTrue(f["url"].startswith("https://"))
                self.assertNotRegex(f["url"], r"/(main|master|latest)/")  # an address whose content does not move
                manage.inside(Path("/data"), f["path"])


class Installer(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        self.root = Path(self.folder.name)
        self.data, self.reuse = self.root / "data", self.root / "reuse"
        self.reuse.mkdir()
        (self.reuse / "some.bin").write_bytes(b"a model")

    def engine(self, path="model.bin", sha=None, ident="test"):
        folder = self.data / "engines" / ident
        folder.mkdir(parents=True, exist_ok=True)
        (folder / "improviser.json").write_text(json.dumps({
            "protocol": 1, "id": ident, "name": "Test", "run": ["{python}", "{here}/engine.py", "{files}"], "license": {"name": "none"},
            "install": {"files": [{"path": path, "url": "http://127.0.0.1/none", "sha256": sha or hashlib.sha256(b"a model").hexdigest()}]}}))
        return manage.engines(self.data)[0][ident]

    def test_install_and_remove(self):
        m = self.engine()
        self.assertIsNone(manage.installed(self.data, m))
        manage.install(self.data, m, [self.reuse], QUIET)
        self.assertEqual((self.data / "models/test/model.bin").read_bytes(), b"a model")
        self.assertEqual(manage.command(self.data, m)[1:], [str(m["folder"]) + "/engine.py", str(self.data / "models/test")])
        manage.remove(self.data, "test", QUIET)
        self.assertFalse((self.data / "models/test").exists())
        self.assertIsNone(manage.installed(self.data, m))
        self.assertTrue((self.reuse / "some.bin").exists())
        self.assertTrue(m["folder"].exists())

    def test_new_needs_ask_for_a_new_installation(self):
        m = self.engine()
        manage.install(self.data, m, [self.reuse], QUIET)
        self.assertIsNotNone(manage.installed(self.data, m))
        self.assertIsNone(manage.installed(self.data, self.engine(path="other.bin")))

    def test_another_file_is_refused(self):
        with self.assertRaises(manage.Problem):  # not the one asked for, and no https address to get it from
            manage.install(self.data, self.engine(sha="0" * 64), [self.reuse], QUIET)
        self.assertFalse(manage.state_file(self.data, "test").exists())

    def test_paths_stay_inside(self):
        for path in ("../out.bin", "/etc/out.bin", "a/../../out.bin", "."):
            with self.assertRaises(manage.Problem):
                manage.install(self.data, self.engine(path=path), [self.reuse], QUIET)
        for ident in ("..", "a/b", "", "A"):
            self.assertIsNone(manage.IDENT.fullmatch(ident))

    def test_the_users_engine_stands_in_for_ours(self):
        self.engine(ident="broken-chords")
        self.assertEqual(manage.engines(self.data)[0]["broken-chords"]["name"], "Test")


class Protocol(unittest.TestCase):
    def test_midi_there_and_back(self):
        notes, pedals = [(0.0, 0.5, 60, 80), (0.25, 1.0, 64, 70), (0.5, 0.3, 60, 90)], [(0.1, 100), (1.0, 0)]
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "a.mid")
            write_midi(path, notes, pedals)
            read, held, length = manage.read_midi(path, 0)
        for a, b in zip(sorted(read), sorted(notes)):
            for x, y in zip(a, b):
                self.assertAlmostEqual(x, y, delta=0.0011)
        self.assertEqual([v for _, v in held], [100, 0])
        self.assertAlmostEqual(length, 1.25, delta=0.002)

    def test_excerpt_keeps_what_rings_and_the_pedal(self):
        start = Start({"notes": [[0, 1, 40, 50], [4, 3, 50, 60], [8, 1, 60, 70]], "pedals": [[3, 90]], "length": 10})
        notes, pedals, length = excerpt(start, 5)
        self.assertEqual((notes, pedals, length), ([(0.0, 2.0, 50, 60), (3.0, 1.0, 60, 70)], [(0.0, 90)], 5.0))

    def test_a_piece_dropped_before_it_began_says_nothing(self):
        lines = [{"type": "start", "piece": 1}, {"type": "stop"}, {"type": "start", "piece": 2, "controls": {"density": 7}}, {"type": "quit"}]
        out = io.StringIO()
        read, write = os.pipe()
        with os.fdopen(read) as source, os.fdopen(write, "w") as sink:
            session = Session(source, out)
            sink.write("not json\n" + "".join(json.dumps(m) + "\n" for m in lines[:3]))
            sink.flush()
            while session.controls["density"] != 1.0:  # clamped, and the last line read
                pass
            self.assertEqual(session.next_start().piece, 2)
            self.assertTrue(session.wants(0.0))
            sink.write(json.dumps(lines[3]) + "\n")
            sink.flush()
            self.assertIsNone(session.next_start())
            self.assertFalse(session.wants(0.0))
        self.assertEqual([json.loads(x) for x in out.getvalue().splitlines()], [{"type": "begin", "piece": 2}])

    def test_the_example_plays_follows_its_settings_and_ends(self):
        def run(density):
            with contextlib.redirect_stdout(io.StringIO()), tempfile.TemporaryDirectory() as data:
                options = type("O", (), dict(prompt=None, prompt_seconds=0, density=density, loudness=0.5, variety=0.5, seconds=30, seed=1,
                                             timeout=20, out=None, verbose=False))
                return manage.attempt(Path(data), manage.engines(Path(data))[0]["broken-chords"], options)
        calm, dense = run(0.0), run(1.0)
        self.assertGreater(len(calm), 30)
        self.assertGreater(len(dense), 2 * len(calm))

    def test_it_ends_with_the_application(self):
        engine = subprocess.Popen([sys.executable, HERE / "broken-chords/engine.py"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  env=dict(os.environ, PYTHONPATH=str(HERE / "lib")))
        with engine.stdout, engine.stdin:
            self.assertIn(b"ready", engine.stdout.readline())
            engine.stdin.close()
            self.assertEqual(engine.wait(10), 0)


if __name__ == "__main__":
    unittest.main()
