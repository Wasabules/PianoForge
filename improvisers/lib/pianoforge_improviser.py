# SPDX-License-Identifier: AGPL-3.0-or-later
"""What an improvising engine written in Python needs to talk to PianoForge: the protocol of improvisers/README.md,
with the standard library only. PianoForge puts this file on the engine's path.

    from pianoforge_improviser import Session
    session = Session()              # the protocol takes stdout: what the engine prints goes to its log
    ...load the model...
    session.ready()
    while (start := session.next_start()):       # the notes to continue, the settings, the seed
        while session.wants(t):                  # waits when it is far enough ahead of what is heard
            session.note(t, duration, key, velocity)
        session.end()

Times are in seconds. The prompt's run from 0 to start.length; the new music's start at 0 where the prompt ends.
"""
import json
import os
import struct
import sys
import threading
import time

PROTOCOL = 1


class Start:
    """What a start message asks for: notes (t, duration, key, velocity) and pedals (t, value 0 to 127) of the prompt,
    its length in seconds, the seed."""

    def __init__(self, message):
        self.notes = [(float(t), float(d), int(k), int(v)) for t, d, k, v in message.get("notes", [])]
        self.pedals = [(float(t), int(v)) for t, v in message.get("pedals", [])]
        self.length = float(message.get("length", 0.0))
        self.seed = int(message.get("seed", 0))
        self.piece = message.get("piece", 0)


class Session:
    def __init__(self, stdin=None, stdout=None):
        if stdout is None:  # the libraries' prints must not mix with the protocol: they go to stderr
            stdout = os.fdopen(os.dup(1), "w", encoding="utf-8", newline="\n")
            sys.stdout.flush()
            os.dup2(2, 1)
        self._out, self._in = stdout, stdin or sys.stdin
        self._changed = threading.Condition()
        self._start, self._quit = None, False
        self._running, self._generation = False, 0
        self.finishing = False                       # "finish": bring the music to its end
        self.position, self.ahead = 0.0, 8.0         # heard so far; how far ahead of it to write
        self.controls = {"density": 0.5, "loudness": 0.5, "variety": 0.5}
        threading.Thread(target=self._read, daemon=True).start()

    # --- What PianoForge says -----------------------------------------------------------------------------------------
    def _read(self):
        for line in self._in:
            try:
                message = json.loads(line)
                kind = message.get("type")
            except (ValueError, AttributeError):
                continue
            with self._changed:
                if kind in ("start", "set"):
                    for name, value in message.get("controls", {}).items():
                        self.controls[name] = min(1.0, max(0.0, float(value)))
                if kind == "start":
                    self._start, self._running, self.finishing, self.position = Start(message), False, False, 0.0
                    self.ahead = float(message.get("ahead", self.ahead))
                elif kind == "position":
                    self.position = float(message.get("t", 0.0))
                elif kind == "finish":
                    self.finishing = True
                elif kind == "stop":
                    self._start, self._running = None, False
                elif kind == "quit":
                    break
                self._changed.notify_all()
        with self._changed:  # asked to quit, or PianoForge gone
            self._quit, self._running, self._start = True, False, None
            self._changed.notify_all()

    def next_start(self):
        """Waits for the next piece to play; None when the engine is to quit."""
        with self._changed:
            self._changed.wait_for(lambda: self._start is not None or self._quit)
            start, self._start, self._running = self._start, None, not self._quit
        if start is not None:
            self._send(type="begin", piece=start.piece)
        return start

    def wants(self, t):
        """Whether the music is to go on past t: waits while t is far enough ahead of what is heard; False once
        stopped (or another start came)."""
        with self._changed:
            self._changed.wait_for(lambda: not self._running or self.finishing or t <= self.position + self.ahead)
            return self._running

    # --- What the engine says -----------------------------------------------------------------------------------------
    def _send(self, **message):
        self._out.write(json.dumps(message, separators=(",", ":")) + "\n")
        self._out.flush()

    def ready(self, **about):
        self._send(type="ready", protocol=PROTOCOL, **about)

    def status(self, text):
        """A line for the window while something long goes on (a model loading)."""
        self._send(type="status", text=text)

    def note(self, t, duration, key, velocity):
        if 0 <= key <= 127 and duration > 0:
            self._send(type="note", t=round(max(0.0, t), 4), d=round(duration, 4), k=int(key), v=min(127, max(1, int(velocity))))

    def pedal(self, t, value):
        self._send(type="pedal", t=round(max(0.0, t), 4), v=min(127, max(0, int(value))))

    def written(self, t):
        """Nothing more will come before t: what is before it can be played."""
        self._send(type="written", t=round(t, 4))

    def end(self):
        """The piece is over (its last note written), or was stopped."""
        self._send(type="end")

    def error(self, text):
        self._send(type="error", text=str(text))


def excerpt(start, seconds):
    """The prompt's last `seconds`: notes and pedals from 0, the pedal down at the cut put back; and its length."""
    begin = max(0.0, start.length - seconds)
    notes = [(max(0.0, t - begin), d if t >= begin else t + d - begin, k, v) for t, d, k, v in start.notes
             if t >= begin or t + d > begin + 0.05]
    before = [v for t, v in start.pedals if t < begin]
    pedals = ([(0.0, before[-1])] if before and before[-1] > 0 else []) + [(t - begin, v) for t, v in start.pedals if t >= begin]
    return notes, pedals, start.length - begin


def write_midi(path, notes, pedals=()):
    """The notes and pedals as a standard MIDI file (a tick is a millisecond), for libraries that read one."""
    events = [(t, 1, 0x90, k, v) for t, d, k, v in notes] + [(t + d, 0, 0x80, k, 0) for t, d, k, v in notes]
    events += [(t, 0, 0xB0, 64, v) for t, v in pedals]
    body, last = bytearray(b"\x00\xff\x51\x03\x07\xa1\x20\x00\xc0\x00"), 0
    for t, _, status, a, b in sorted(events):
        tick = max(last, round(t * 1000))
        delta, last = tick - last, tick
        length = [delta & 127]
        while delta := delta >> 7:
            length.append(delta & 127 | 128)
        body += bytes(reversed(length)) + bytes((status, a, b))
    body += b"\x00\xff\x2f\x00"
    with open(path, "wb") as f:
        f.write(b"MThd" + struct.pack(">IHHH", 6, 0, 1, 500) + b"MTrk" + struct.pack(">I", len(body)) + bytes(body))


def run(load, play):
    """An engine's main: `load(session)` returns its model, `play(session, model, start)` writes a piece. An error
    while playing is told to PianoForge, and the engine goes on to the next start."""
    session = Session()
    try:
        model = load(session)
    except Exception as e:  # noqa: BLE001 (whatever it is, PianoForge has to know)
        session.error(f"{type(e).__name__}: {e}")
        raise
    session.ready()
    while start := session.next_start():
        began = time.time()
        try:
            play(session, model, start)
        except Exception as e:  # noqa: BLE001
            import traceback
            traceback.print_exc()
            session.error(f"{type(e).__name__}: {e}")
        session.end()
        print(f"played for {time.time() - began:.0f} s", file=sys.stderr)
