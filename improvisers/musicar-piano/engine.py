# SPDX-License-Identifier: AGPL-3.0-or-later
"""musicAR (Dmytro Hilei) as an improvising engine: the small model here, the large one from ../musicar-large. The model
writes a few notes at a time from the last hundreds, so that the settings are followed within a few seconds; the density
goes to its own controller, the loudness moves its velocities, and a pedal is changed with the bass, the model writing
none. It plays 129 instruments: told that the window is a piano's, and that every note is (program 0)."""
import os
import sys

from pianoforge_improviser import excerpt, run

FILES = sys.argv[1]
BIN = 0.02           # seconds, the model's unit of time
CONTEXT, CHUNK = 320, 24


def load(session):
    session.status("Loading the model...")
    import musicar
    import torch
    torch.set_num_threads(max(1, min(4, (os.cpu_count() or 2) // 3)))
    return torch, musicar.from_pretrained(os.path.join(FILES, "model", "model.safetensors"))


def words(notes):
    """(key, velocity, duration, time since the note before) of each note, in the model's units."""
    out, last = [], None
    for t, d, k, v in sorted((round(t / BIN), d, k, v) for t, d, k, v in notes):
        out.append((k, min(31, v * 32 // 128), min(511, max(1, round(d / BIN))), min(511, t - last) if last is not None else 0))
        last = t
    return out


def play(session, loaded, start):
    from musicar.generation.sampling import generate
    torch, generator = loaded
    torch.manual_seed(start.seed)
    model, device = generator.model, generator.device
    notes, _, length = excerpt(start, 60)
    history = words(notes)[-CONTEXT:]
    if history:
        clock = max(round(t / BIN) for t, *_ in notes) * BIN - length  # the last note played, before 0
        asked = sum(v for *_, v in notes) / len(notes)
    else:  # a chord to start from: C major, softly
        history, clock, asked = [(k, 12, 80, 0) for k in (48, 55, 64, 72)], -0.5, 50.0
    piano = torch.zeros(1, model.config.n_programs, device=device)
    piano[0, 0] = 1
    window = (piano, torch.zeros(1, dtype=torch.long, device=device))  # its instruments; no density of its own (0)
    bass, pedalled = None, -9.0
    loud = asked  # the model's own mean loudness, followed: the setting is reached by what it lacks
    while session.wants(clock):
        c = session.controls
        rows = torch.tensor(history[-CONTEXT:], device=device).T
        with torch.inference_mode():
            made = generate(model, *(r[None] for r in rows), CHUNK, program=0, cond=window, min_new=CHUNK,  # (no end)
                            temperature=0.8 + 0.3 * c["variety"], min_p=0.02, target_nps=1.0 * 14.0 ** c["density"],
                            dt_seconds=BIN, cuda_graph=False, max_gap=2.5)
        for key, velocity, duration, gap in zip(*(m[0, rows.shape[1]:].tolist() for m in made[:4])):
            if not session.wants(clock):
                return
            clock += gap * BIN
            history.append((key, velocity, duration, gap))
            if clock < 0 or key > 127:
                continue
            played = velocity * 4 + 2
            loud += 0.03 * (played - loud)
            session.note(clock, max(0.08, duration * BIN), key, played + (30 + 65 * c["loudness"]) - loud)
            if key < 55 and key != bass and clock - pedalled > 0.45:
                session.pedal(clock + 0.01, 0)
                session.pedal(clock + 0.09, 100)
                bass, pedalled = key, clock
            session.written(clock)
        history = history[-CONTEXT:]


if __name__ == "__main__":
    run(load, play)
