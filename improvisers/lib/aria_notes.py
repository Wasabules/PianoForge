# SPDX-License-Identifier: AGPL-3.0-or-later
"""The words of ariautils' AbsTokenizer (Aria, and the RWKV-7 trained with it), as notes and back: a note is
("piano", key, velocity), ("onset", ms), ("dur", ms); "<T>" starts the next 5 s."""
import os
import tempfile

from pianoforge_improviser import excerpt, write_midi

STEP = 5.0  # seconds between two "<T>"


def prompt_words(tokenizer, start, seconds, whole=False):
    """The prompt's last `seconds` in words, without an end; and the time of its last "<T>". With `whole`, silence is
    put in front so that the prompt lasts a whole number of steps, and the words end with the step that begins the new
    music. The pedal is played as longer notes, as in the models' training."""
    from ariautils.midi import MidiDict
    notes, pedals, length = excerpt(start, seconds)
    if whole:
        shift = -length % STEP
        notes, pedals, length = [(t + shift, d, k, v) for t, d, k, v in notes], [(t + shift, v) for t, v in pedals], length + shift
    if not notes:
        return [], 0.0, length
    handle, path = tempfile.mkstemp(suffix=".mid")
    os.close(handle)
    try:
        write_midi(path, notes, pedals)
        words = tokenizer.tokenize(MidiDict.from_midi(path), remove_preceding_silence=False, add_dim_tok=False, add_eos_tok=False)
    finally:
        os.unlink(path)
    steps = words.count("<T>")
    if whole:
        words += ["<T>"] * (round(length / STEP) - steps)
        steps = words.count("<T>")
    return words, steps * STEP, length


class Reader:
    """Words one by one into the session's notes. `origin` is the time of the step the first word falls in, where the
    new music starts at 0."""

    def __init__(self, session, origin):
        self.session, self.step, self.note, self.onset = session, origin, None, None
        self.time = 0.0  # the last onset

    def add(self, word):
        if word == "<T>":
            self.step += STEP
            self.time = max(self.time, self.step)
            self.session.written(self.time)
        elif isinstance(word, tuple) and word[0] == "piano":
            self.note, self.onset = word[1:], None
        elif isinstance(word, tuple) and word[0] == "onset" and self.note:
            self.onset = self.step + word[1] / 1000
        elif isinstance(word, tuple) and word[0] == "dur" and self.note and self.onset is not None:
            if self.onset >= 0:
                self.session.note(self.onset, word[1] / 1000, *self.note)
                self.time = max(self.time, self.onset)
                self.session.written(self.time)
            self.note = None
