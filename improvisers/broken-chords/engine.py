# SPDX-License-Identifier: AGPL-3.0-or-later
"""The smallest whole engine: broken chords under a slow melody, in the key of the prompt. Copy this folder, change
its id and its name, and write another play()."""
import random

from pianoforge_improviser import run

SCALES = {"major": (0, 2, 4, 5, 7, 9, 11), "minor": (0, 2, 3, 5, 7, 8, 10)}
NEXT = {0: (3, 5, 4, 1), 1: (4, 6), 2: (5, 3), 3: (4, 0, 1), 4: (0, 5, 0), 5: (3, 1, 4), 6: (0,)}  # degree -> degrees


def key_of(notes):
    """The scale that holds most of the notes (by duration), its tonic heard most; C major when there are none."""
    weight = [0.0] * 12
    for _, duration, key, _ in notes:
        weight[key % 12] += min(duration, 2.0)
    fit = lambda tonic, scale: sum(weight[(tonic + s) % 12] for s in scale) + 0.5 * weight[tonic] + 0.3 * weight[(tonic + 7) % 12]
    return max(((t, s) for t in range(12) for s in SCALES.values()), key=lambda x: fit(*x))


def play(session, _, start):
    rng = random.Random(start.seed)
    tonic, scale = key_of(start.notes)
    tone = lambda degree: 36 + tonic + 12 * (degree // 7) + scale[degree % 7]
    t, chord, melody = 0.0, 0, 21
    while session.wants(t):
        c = session.controls
        last = session.finishing
        chord = 0 if last else chord
        steps = 8 if last else (4, 6, 8, 12, 16)[min(4, int(c["density"] * 5))]
        loud, bar = 30 + 60 * c["loudness"], 4.0 if last else 3.0
        session.pedal(t, 0)
        session.pedal(t + 0.08, 100)
        session.note(t, bar, tone(chord), loud)
        shape = [chord + d for d in (4, 7, 9, 11, 14, 11, 9, 7)]
        for i in range(1, 5 if last else steps):
            at = t + bar * i / steps
            session.note(at, bar - bar * i / steps, tone(shape[(i - 1) % 8]), loud * rng.uniform(0.75, 0.95))
        if last or rng.random() < 0.8:
            melody = min(28, max(17, melody + rng.choice((-2, -1, 1, 2)) * (1 + (rng.random() < c["variety"] / 2))))
            nearest = min((chord + d + 7 * o for d in (0, 2, 4) for o in range(5)), key=lambda x: abs(x - melody))
            session.note(t, bar * 0.9, tone(nearest), loud * 1.25)
        t += bar
        session.written(t)
        if last:
            return
        chord = rng.choice(NEXT[chord])


if __name__ == "__main__":
    run(lambda session: None, play)
