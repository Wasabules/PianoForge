# SPDX-License-Identifier: AGPL-3.0-or-later
"""Autopilot: can a few musical rules improvise on a theme well enough to be worth a mode of the application?

A theme (some bars of a MIDI file whose tempo map follows the score) is analysed: its melody, its chords pulse by
pulse, its key. A piece is then built on it, chorus after chorus, on the theme's own chords: the theme, variations
further and further from it, a calm one, the theme again, an ending. Three styles: ambient, jazz, classical.

    python studies/autopilot.py <theme.mid> --style ambient --bars 0:8 --pulse 1 --out piece.mid [--seed 1]

--pulse is the length of a pulse in quarter notes (0.5: the eighth), --bars the theme's bars, --pickup the pulses
of its upbeat. Everything is drawn from the seed: the same command gives the same piece.
"""
import argparse
import math
import random
import struct
from collections import defaultdict

PPQ = 480
# Chord qualities: the tones that name them, for the analysis.
QUALITIES = {"maj": (0, 4, 7), "min": (0, 3, 7), "7": (0, 4, 7, 10), "m7": (0, 3, 7, 10), "maj7": (0, 4, 7, 11),
             "dim7": (0, 3, 6, 9), "m7b5": (0, 3, 6, 10)}
NAMES = ["C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"]
MAJOR = (0, 2, 4, 5, 7, 9, 11)
MINOR = (0, 2, 3, 5, 7, 8, 10)


# --- Reading and analysing the theme ---------------------------------------------------------------------------------

def read_midi(path):
    """Notes (start, length, pitch, velocity, track) in quarter notes, the first key and metre, the mean tempo."""
    data = open(path, "rb").read()
    header, _, tracks, division = struct.unpack(">IHHH", data[4:14])
    at, notes, tempos = 8 + header, [], []

    def number(i):
        value = 0
        while True:
            byte = data[i]
            i += 1
            value = value << 7 | byte & 127
            if byte < 128:
                return value, i

    for track in range(tracks):
        size = struct.unpack(">I", data[at + 4:at + 8])[0]
        i, end, tick, status, held = at + 8, at + 8 + size, 0, 0, defaultdict(list)
        while i < end:
            delta, i = number(i)
            tick += delta
            if data[i] == 0xFF:
                kind = data[i + 1]
                length, i = number(i + 2)
                if kind == 0x51:
                    tempos.append((tick / division, int.from_bytes(data[i:i + length], "big") / 1e6))
                i += length
                continue
            if data[i] in (0xF0, 0xF7):
                length, i = number(i + 1)
                i += length
                continue
            if data[i] & 128:
                status = data[i]
                i += 1
            if status & 0xF0 in (0xC0, 0xD0):
                i += 1
                continue
            a, b = data[i], data[i + 1]
            i += 2
            if status & 0xF0 == 0x90 and b:
                held[a].append((tick, b))
            elif status & 0xF0 in (0x80, 0x90) and held[a]:
                start, velocity = held[a].pop(0)
                notes.append((start / division, (tick - start) / division, a, velocity, track))
        at = end
    return sorted(notes), sorted(tempos)


def analyse(notes, tempos, bars, pulse, pickup, beats=4, melody_track=None):
    """The theme in pulses: melody [(start, length, pitch, velocity)], one chord (root, quality) per pulse, the key."""
    first, last = bars[0] * beats, bars[1] * beats
    inside = [(s / pulse - first, d / pulse, p, v, t) for s, d, p, v, t in notes]
    inside = [n for n in inside if -pickup - 0.05 <= n[0] < last - first - 0.05]
    right = melody_track if melody_track is not None else min(t for *_, t in inside)
    # The melody: the right hand's highest note at each onset, unless a higher one still rings above it.
    onsets = defaultdict(list)
    for s, d, p, v, t in inside:
        if t == right:
            onsets[round(s * 12) / 12].append((p, d, v))
    melody = []
    for s in sorted(onsets):
        p, d, v = max(onsets[s])
        if melody and melody[-1][2] > p + 4 and melody[-1][0] + melody[-1][1] > s + 0.3:
            continue
        melody.append((s, d, p, v))
    melody = [(s, min(d, (melody[i + 1][0] - s) if i + 1 < len(melody) else d), p, v)
              for i, (s, d, p, v) in enumerate(melody)]
    if sorted(p for _, _, p, _ in melody)[len(melody) // 2] < 65: # a low theme: an octave up, clear of the left hand
        melody = [(s, d, p + 12, v) for s, d, p, v in melody]
    # The key: Krumhansl and Kessler's profiles.
    total = [0.0] * 12
    for s, d, p, v, _ in inside:
        total[p % 12] += min(d, 4)
    kk = {"maj": (6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88),
          "min": (6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17)}

    def correlation(a, b):
        ma, mb = sum(a) / 12, sum(b) / 12
        return sum((x - ma) * (y - mb) for x, y in zip(a, b)) / math.sqrt(
            sum((x - ma) ** 2 for x in a) * sum((y - mb) ** 2 for y in b))

    key = max(((r, m) for r in range(12) for m in kk),
              key=lambda k: correlation(total, [kk[k[1]][(i - k[0]) % 12] for i in range(12)]))
    scale = {(key[0] + i) % 12 for i in (MAJOR if key[1] == "maj" else MINOR)} | ({(key[0] + 11) % 12} if key[1] == "min" else set())
    # The chords: each pulse's pitch classes by the time they sound, the bass weighing more; the best path, a change
    # costing less on a bar line than inside a bar.
    states = [(r, q) for r in range(12) for q in QUALITIES]
    count = int(last - first)
    fits = []
    for k in range(count):
        weight, bass = [0.0] * 12, None
        for s, d, p, v, _ in inside:
            overlap = min(s + d, k + 1) - max(s, k)
            if overlap > 0.05:
                weight[p % 12] += overlap * (1.3 if p < 55 else 1.0)
                bass = p if bass is None else min(bass, p)
        whole = sum(weight) or 1.0
        row = {}
        for r, q in states:
            tones = {(r + i) % 12 for i in QUALITIES[q]}
            score = sum(w if i in tones else -1.1 * w for i, w in enumerate(weight)) / whole
            score -= 0.10 * sum(1 for i in tones if weight[i] < 0.04 * whole) + 0.03 * (len(tones) - 3)
            score += 0.35 if bass is not None and bass % 12 == r else 0.0
            score += 0.05 * sum(i in scale for i in tones) / len(tones)
            row[r, q] = score
        fits.append(row)
    best, back = dict(fits[0]), []
    for k in range(1, count):
        change = 0.25 if k % beats == 0 else 0.35 if k % 2 == 0 else 0.55
        leader = max(best, key=best.get)
        now, origin = {}, {}
        for state in states:
            origin[state] = state if best[state] >= best[leader] - change else leader
            now[state] = fits[k][state] + max(best[state], best[leader] - change)
        best = now
        back.append(origin)
    path = [max(best, key=best.get)]
    for origin in reversed(back):
        path.append(origin[path[-1]])
    chords = path[::-1]
    # The key again, with the chords known: a theme mostly starts and ends on its tonic, and its dominant leads there.
    def tonality(k):
        r, m = k
        triad = "min" if m == "min" else "maj"
        likes = lambda c: c[0] == r and c[1].startswith(triad)
        score = correlation(total, [kk[m][(i - r) % 12] for i in range(12)]) + 0.10 * likes(chords[0]) + 0.10 * likes(chords[-1])
        leads = sum(1 for a, b in zip(chords, chords[1:]) if a[0] == (r + 7) % 12 and a[1] in ("7", "maj") and likes(b))
        return score + 0.05 * min(leads, 4)

    key = max(((r, m) for r in range(12) for m in kk), key=tonality)
    here = [q for at, q in tempos if first * pulse <= at < last * pulse] or [tempos[0][1]]
    return {"melody": melody, "chords": chords, "key": key, "pulses": count, "beats": beats,
            "seconds": sorted(here)[len(here) // 2] * pulse}


# --- Harmony per style ------------------------------------------------------------------------------------------------

def colour(chord, following, style, key):
    """The chord as the style plays it: (root, chord tones the hands use, scale the melody moves on)."""
    root, quality = chord
    dominant = quality == "7" or (quality == "maj" and following is not None and (following[0] - root) % 12 == 5
                                  and following != chord and root == (key[0] + 7) % 12)
    diatonic = [(key[0] + i) % 12 for i in (MAJOR if key[1] == "maj" else MINOR)]
    third_minor = quality in ("min", "m7", "m7b5", "dim7")
    if quality == "dim7":
        tones, scale = (0, 3, 6, 9), (0, 2, 3, 5, 6, 8, 9, 11)
    elif quality == "m7b5":
        tones, scale = (0, 3, 6, 10), (0, 1, 3, 5, 6, 8, 10)
    elif dominant:
        to_minor = following is not None and following[1] in ("min", "m7") and (following[0] - root) % 12 == 5
        tones = (0, 4, 7, 10) if style != "ambient" else (0, 5, 7, 10)
        scale = (0, 1, 4, 5, 7, 8, 10) if to_minor else (0, 2, 4, 5, 7, 9, 10)
    elif third_minor:
        tones = {"classical": (0, 3, 7), "jazz": (0, 3, 7, 10), "ambient": (0, 3, 7, 2)}[style]
        scale = (0, 2, 3, 5, 7, 9, 10) if style == "jazz" else tuple(sorted({0, 3, 7} | {(p - root) % 12 for p in diatonic} - {4, 11 if root != key[0] else 4}))
    else:
        tones = {"classical": (0, 4, 7), "jazz": (0, 4, 7, 11), "ambient": (0, 4, 7, 2)}[style]
        scale = tuple(sorted({0, 4, 7} | {(p - root) % 12 for p in diatonic} - {3, 8 if style != "classical" else 3}))
    colours = {"jazz": {2, 9} if not third_minor else {2, 5}, "ambient": {2, 7}, "classical": set()}[style]
    if dominant and style == "jazz":
        colours = {1, 8} if 1 in scale else {2, 9}
    avoid = {5} if not third_minor and not (dominant and style == "ambient") else ({8} if style == "jazz" else set())
    return {"root": root, "dominant": dominant, "tones": {(root + i) % 12 for i in tones},
            "colours": {(root + i) % 12 for i in colours}, "scale": {(root + i) % 12 for i in scale} | {(root + i) % 12 for i in tones},
            "avoid": {(root + i) % 12 for i in avoid}, "third": (root + (3 if third_minor else 4)) % 12,
            "seventh": (root + (10 if dominant or third_minor else 11)) % 12 if quality != "dim7" else (root + 9) % 12,
            "ninth": (root + (1 if 1 in colours else 2)) % 12, "fifth": (root + (6 if quality in ("dim7", "m7b5") else 7)) % 12}


def reharmonise(chords, rng):
    """Jazz: where a chord has lasted a bar and another follows, the second half leads there (ii V of what comes)."""
    out = list(chords)
    for k in range(4, len(chords), 4):
        root, quality = chords[k]
        if len(set(chords[k - 4:k])) == 1 and chords[k - 4] != chords[k] and quality in ("maj", "maj7", "min", "m7"):
            minor = quality in ("min", "m7")
            out[k - 2] = ((root + 2) % 12, "m7b5" if minor else "m7")
            out[k - 1] = ((root + 7) % 12, "7")
        elif len(set(chords[k - 4:k])) == 1 and chords[k - 4] == chords[k] and rng.random() < 0.5:
            out[k - 1] = ((root + 7) % 12, "7") # the same chord goes on: its own dominant between
    return out


# --- The melody -------------------------------------------------------------------------------------------------------

# Rhythms of a bar of four pulses, by density (0 calm to 2 lively).
RHYTHMS = {
    "ambient": [[(0, 3)], [(0, 2), (2, 2)], [(1, 3)], [(0, 1.5), (1.5, .5), (2, 2)], [(0, 1), (1, 1), (2, 2)], [(.5, .5), (1, 1), (2, 1.5)],
                [(0, .5), (.5, .5), (1, 1), (2, 1), (3, 1)], [(0, 1), (1, .5), (1.5, .5), (2, .5), (2.5, 1.5)]],
    "jazz": [[(0, 2), (2.5, 1.5)], [(.5, .5), (1, 1.5), (2.5, 1)], [(0, 1.5), (1.5, 1), (3, 1)], [(.5, .5), (1, .5), (1.5, 1), (3, .5), (3.5, .5)],
             [(0, .5), (.5, .5), (1, .5), (1.5, .5), (2, 1.5)], [(.5, .5), (1, .5), (1.5, .5), (2, .5), (2.5, .5), (3, .5), (3.5, .5)],
             [(0, 1 / 3), (1 / 3, 1 / 3), (2 / 3, 1 / 3), (1, .5), (1.5, .5), (2, .5), (2.5, 1)], [(0, .5), (.5, .5), (1, 1 / 3), (4 / 3, 1 / 3), (5 / 3, 1 / 3), (2, .5), (2.5, .5), (3, 1)]],
    "classical": [[(0, 2), (2, 1), (3, 1)], [(0, 1.5), (1.5, .5), (2, 2)], [(0, 1), (1, .5), (1.5, .5), (2, 1), (3, 1)], [(0, 1), (1, 1), (2, .5), (2.5, .5), (3, 1)],
                  [(i / 2, .5) for i in range(6)] + [(3, 1)], [(0, .5), (.5, .25), (.75, .25), (1, .5), (1.5, .5), (2, .5), (2.5, .5), (3, 1)],
                  [(i / 3, 1 / 3) for i in range(9)] + [(3, 1)], [(i / 4, .25) for i in range(8)] + [(2, .5), (2.5, .5), (3, 1)]],
}


def rhythm_plan(style, bars, density, rng):
    """One rhythm per bar: a bar's idea comes back (a b a c), each phrase of four ends on a long note and a breath."""
    table = RHYTHMS[style]
    centre = density * (len(table) - 1)

    def draw():
        return min(len(table) - 1, max(0, round(rng.gauss(centre, 1.0))))

    plan = []
    for phrase in range(0, bars, 4):
        a, b, c = draw(), draw(), draw()
        shape = [a, b, a, c] if rng.random() < 0.6 else [a, a, b, c]
        for k, r in enumerate(shape[:min(4, bars - phrase)]):
            rhythm = list(table[r])
            if k == 3: # the end of the phrase: what is after the third pulse is silence
                rhythm = [(s, d) for s, d in rhythm if s < 2] + [(2.0, 1.4)]
                rhythm = [(s, min(d, 2 - s) if s < 2 else d) for s, d in rhythm]
            plan.append(rhythm)
    return plan


def skeleton(theme):
    """What the ear keeps of the theme: at each half bar, its longest melody note."""
    marks = {}
    for half in range(0, theme["pulses"], 2):
        best = None
        for s, d, p, _ in theme["melody"]:
            overlap = min(s + d, half + 2) - max(s, half) + (0.4 if abs(s - half) < 0.1 else 0.0)
            if overlap > 0.2 and (best is None or overlap > best[0]):
                best = (overlap, p)
        if best:
            marks[half] = best[1]
    return marks


def improvise(theme, harmony, style, density, fidelity, lift, rng):
    """A chorus of melody: the rhythms drawn, then the pitches by a beam search over the whole chorus."""
    marks = skeleton(theme)
    low, high = {"ambient": (62, 91), "jazz": (60, 88), "classical": (60, 91)}[style]
    slots = []
    for bar, rhythm in enumerate(rhythm_plan(style, theme["pulses"] // 4, density, rng)):
        slots += [(bar * 4 + s, d) for s, d in rhythm]
    mean = sum(marks.values()) / len(marks)
    beam = [(0.0, [])]
    for index, (start, length) in enumerate(slots):
        chord = harmony[min(int(start + 1e-6), len(harmony) - 1)]
        following = harmony[min(int(start + length + 1e-6), len(harmony) - 1)]
        strong = abs(start - round(start / 2) * 2) < 0.01
        on_pulse = abs(start - round(start)) < 0.01
        near = int(start // 2) * 2
        target = marks.get(near, mean) + lift
        place = (start % 16) / 16
        arch = 3.5 * math.sin(math.pi * place) - 1.0 # up, then down, over each phrase
        aim = fidelity * target + (1 - fidelity) * (mean + lift + arch)
        grown = []
        for cost, line in beam:
            for pitch in range(low, high + 1):
                pc = pitch % 12
                if pc not in chord["scale"]:
                    continue
                c = cost + 0.05 * abs(pitch - aim) * (1.6 if strong else 0.8)
                if strong and pitch == marks.get(near, -99) + 0:
                    c -= 1.6 * fidelity
                if pc in chord["tones"]:
                    c += 0.0
                elif pc in chord["colours"]:
                    c += 0.25 if length >= 1 or strong else 0.05
                else:
                    c += (1.5 if strong else 0.8 if on_pulse else 0.25) + 0.9 * max(0.0, length - 0.5)
                if pc in chord["avoid"] and length >= 0.5:
                    c += 1.5
                if length > 1.2 and pc not in following["scale"]:
                    c += 0.8
                if line:
                    step = pitch - line[-1]
                    size = abs(step)
                    c += (0.75 if size == 0 else 0.0 if size <= 2 else 0.18 if size <= 4 else 0.5 if size <= 7 else 1.1 if size <= 12 else 4.0)
                    if len(line) > 1:
                        before = line[-1] - line[-2]
                        if abs(before) > 4 and (step * before > 0 or size > 4): # a leap is followed by a step back
                            c += 0.8
                        if pitch == line[-2] and size:
                            c += 0.35 # no trill by accident
                        if len(line) > 2 and pitch == line[-2] and line[-1] == line[-3]:
                            c += 1.2
                        was_foreign = previous_foreign(line, slots, harmony, index - 1)
                        if was_foreign and size > 2: # a foreign note resolves by step
                            c += 1.4
                c += rng.random() * 0.55
                grown.append((c, line + [pitch]))
        grown.sort(key=lambda g: g[0])
        kept, seen = [], defaultdict(int)
        for g in grown: # a beam that keeps different endings
            if seen[tuple(g[1][-2:])] < 2:
                seen[tuple(g[1][-2:])] += 1
                kept.append(g)
            if len(kept) == 60:
                break
        beam = kept
    line = beam[0][1]
    return [(s, d, p) for (s, d), p in zip(slots, line)]


def previous_foreign(line, slots, harmony, index):
    chord = harmony[min(int(slots[index][0] + 1e-6), len(harmony) - 1)]
    return line[-1] % 12 not in chord["tones"] | chord["colours"]


def state_theme(theme, harmony, style, ornament, rng):
    """The theme itself, a few of its long notes ornamented."""
    out = []
    melody = theme["melody"]
    for i, (s, d, p, _) in enumerate(melody):
        after = melody[i + 1] if i + 1 < len(melody) else None
        if ornament and s >= 0 and d >= 0.95 and after is not None and rng.random() < ornament:
            chord = harmony[min(int(s), len(harmony) - 1)]
            upper = next(q for q in range(p + 1, p + 4) if q % 12 in chord["scale"] or q == p + 3)
            if style == "classical": # a turn before the next note
                lower = next(q for q in range(p - 1, p - 4, -1) if q % 12 in chord["scale"] or q == p - 3)
                quarter = min(0.25, d / 6)
                out.append((s, d - 4 * quarter, p))
                out += [(s + d - (4 - k) * quarter, quarter, q) for k, q in enumerate((upper, p, lower, p))]
            elif style == "jazz": # an approach to the next note, from a half step below
                out.append((s, d - 0.5, p))
                out.append((s + d - 0.5, 0.5, after[2] - 1))
            else: # an echo an octave up
                out.append((s, d, p))
                if p + 12 <= 96:
                    out.append((s + 0.5, 0.5, p + 12))
        else:
            out.append((s, d, p))
    return out


# --- The left hand ----------------------------------------------------------------------------------------------------

def near(pc, centre, low, high):
    """This pitch class's note closest to `centre`, within the range."""
    return min((p for p in range(low, high + 1) if p % 12 == pc), key=lambda p: (abs(p - centre), p))


def spans(harmony):
    """The stretches one chord lasts, cut at each bar: [(start, length, chord)]."""
    out = []
    for k, chord in enumerate(harmony):
        if out and out[-1][2]["name"] == chord["name"] and k % 4 != 0:
            out[-1][1] += 1
        else:
            out.append([k, 1, chord])
    return out


def accompany(harmony, style, density, rng, state):
    """The left hand (and the inner voices): [(start, length, pitch, weight)], weight against the melody's level."""
    out, parts = [], spans(harmony)
    for i, (start, length, chord) in enumerate(parts):
        bass = near(chord["root"], state.get("bass", 41), 31 if style != "classical" else 36, 50)
        state["bass"] = round(0.6 * bass + 0.4 * 41)
        if style == "ambient":
            out.append((start, length, bass, 0.80))
            if length >= 3 and bass >= 38 and rng.random() < 0.4:
                out.append((start, length, bass - 12, 0.6))
            ladder = [p for p in range(bass + 5, 70) if p % 12 in chord["tones"]]
            ladder = [p for k, p in enumerate(ladder) if k == 0 or p - ladder[0] >= 5 or k % 2 == 0]
            step = 0.5 if density > 0.35 or length < 4 else 1.0 # a short chord still gets its ladder
            climb = ladder[:max(2, min(len(ladder), 5))]
            order = climb + climb[-2:0:-1]
            for k in range(1, int(length / step)):
                if rng.random() < 0.88:
                    out.append((start + k * step, length - k * step, order[(k - 1) % len(order)], 0.62 + 0.05 * rng.random()))
        elif style == "classical":
            tones = [near(pc, c, bass + 3, 66) for pc, c in ((chord["fifth"], bass + 8), (chord["third"], bass + 16))]
            upper = near(chord["root"], bass + 13, bass + 7, 66)
            cell = [bass, tones[0], tones[1], tones[0]] if density < 0.5 else [bass, tones[0], upper, tones[1], upper, tones[0]]
            step = 0.5 if density < 0.5 else 1 / 3
            for k in range(int(round(length / step))):
                p = cell[k % len(cell)]
                out.append((start + k * step, length - k * step if k == 0 else step * 1.6, p, 0.78 if k == 0 else 0.60))
        else: # jazz: a bass in two, and rootless voicings between
            out.append((start, min(length, 2) * 0.95, bass, 0.80))
            following = parts[i + 1][2] if i + 1 < len(parts) else chord
            if length >= 3:
                out.append((start + 2, 1.0 if density > 0.3 else 1.9, near(chord["fifth"], bass, 31, 52), 0.72))
            if density > 0.3 and length >= 2 and following["name"] != chord["name"]: # a half step into the next root
                target = near(following["root"], state["bass"], 31, 50)
                out.append((start + length - 1, 0.95, target + rng.choice((-1, 1)), 0.70))
            centre = state.get("voicing", 57.0)
            voicing = sorted({near(pc, centre + o, 50, 69) for pc, o in ((chord["third"], -3), (chord["seventh"], 2), (chord["ninth"], 6))})
            state["voicing"] = 0.7 * sum(voicing) / len(voicing) + 0.3 * 57
            hits = [(0.0, length)] if density < 0.3 else [(0.5, 1.2), (2.5, 1.3)] if rng.random() < 0.6 else [(1.0, 1.0), (2.5, 1.3)]
            for at, d in hits:
                if at < length:
                    out += [(start + at, min(d, length - at), p, 0.58) for p in voicing]
    return out


def make_room(accompaniment, melody):
    """The inner voices leave the melody alone: none a half step from it (or an octave more), none above it."""
    out = []
    for s, d, p, w in accompaniment:
        sounding = [q for t, e, q in melody if t < s + min(d, 1.5) - 0.05 and t + max(e, 0.5) > s + 0.05]
        if p > 50 and any(abs(p - q) in (1, 13) or p >= q - 1 for q in sounding):
            if p - 12 > 50 and not any(abs(p - 12 - q) in (1, 13) for q in sounding):
                out.append((s, d, p - 12, w))
            continue
        out.append((s, d, p, w))
    return out


# --- The piece --------------------------------------------------------------------------------------------------------

# Choruses: (kind, density 0 to 1, fidelity to the theme 0 to 1, transposition of the melody's aim, level).
FORMS = {
    "ambient": [("theme", .2, 1, 0, .92), ("solo", .3, .75, 3, .95), ("solo", .6, .45, 6, 1.05), ("solo", .1, .6, 8, .85), ("theme", .25, 1, 0, .85)],
    "jazz": [("theme", .2, 1, 0, .95), ("solo", .4, .7, 2, 1.0), ("solo", .75, .4, 5, 1.1), ("solo", .45, .6, 2, .95), ("theme", .2, 1, 0, .88)],
    "classical": [("theme", .3, 1, 0, .95), ("solo", .4, .85, 2, 1.0), ("solo", .8, .65, 5, 1.12), ("solo", .3, .7, -2, .85), ("theme", .3, 1, 0, .92)],
}
PACE = {"ambient": 1.18, "jazz": 1.0, "classical": 1.0} # the pulse against the theme's own


def compose(theme, style, seed):
    rng = random.Random(seed)
    chords = theme["chords"]

    def dress(chords):
        out = []
        for k, chord in enumerate(chords):
            following = next((c for c in chords[k + 1:] + chords[:1] if c != chord), None)
            out.append(dict(colour(chord, following, style, theme["key"]), name=chord))
        return out

    themes_own = dress(chords)
    pulses = theme["pulses"]
    pickup = max(0.0, -theme["melody"][0][0])
    lead = 4 if style != "classical" or pickup > 0 else 0 # the accompaniment first, a bar
    notes, pedals, sections = [], [], []
    state = {}
    if lead:
        notes += [(s, d, p, w * 0.9) for s, d, p, w in accompany([themes_own[0]] * 4, style, 0.2, rng, state)]
        pedals.append(0.0)
    at = float(lead)
    for number, (kind, density, fidelity, lift, level) in enumerate(FORMS[style]):
        sections.append((at, level, kind))
        harmony = dress(reharmonise(chords, rng)) if style == "jazz" and kind == "solo" else themes_own
        if kind == "theme":
            melody = state_theme(theme, harmony, style, 0.0 if number == 0 else 0.45, rng)
        else:
            melody = improvise(theme, harmony, style, density, fidelity, lift, rng)
        for s, d, p in melody:
            phrase = math.sin(math.pi * ((s % 16) / 16)) # the phrase swells and settles
            notes.append((at + s, d, p, level * (1.0 + 0.10 * phrase + 0.03 * (abs(s - round(s / 2) * 2) < 0.01))))
            if style == "classical" and density > 0.7 and d >= 0.95 and p > 70: # sixths and thirds at the climax
                chord = harmony[min(max(int(s), 0), pulses - 1)]
                notes.append((at + s, d, next(q for q in range(p - 3, p - 10, -1) if q % 12 in chord["tones"]), level * 0.8))
        for s, d, p, w in make_room(accompany(harmony, style, density, rng, state), melody):
            notes.append((at + s, d, p, w * level))
        pedals += [at + s for s, _, _ in spans(harmony)]
        at += pulses
    # The ending: the tonic, spread from the bass up, and left to ring.
    tonic = colour((theme["key"][0], "maj" if theme["key"][1] == "maj" else "min"), None, style, theme["key"])
    root = near(tonic["root"], 38, 31, 44)
    final = [root, near(tonic["fifth"], root + 7, root + 5, 60), near(tonic["third"], root + 16, root + 12, 66)]
    final += [near(tonic["ninth"], root + 26, 60, 80)] if style != "classical" else [near(tonic["root"], root + 24, 60, 76)]
    final += [near(tonic["fifth"], root + 31, 66, 86)]
    pedals.append(at)
    for k, p in enumerate(final):
        notes.append((at + 0.22 * k, 7.0 - 0.22 * k, p, 0.72))
    return perform(notes, pedals, sections, at, theme, style, rng)


def perform(notes, pedals, sections, end, theme, style, rng):
    """Pulses to seconds, weights to velocities: the rubato, the swing, the pedal, small unevennesses."""
    base = theme["seconds"] * PACE[style]
    base = min(max(base, 0.62), 1.15)
    grid, clock, times = 0.125, 0.0, [0.0]
    sway = 0.0
    for k in range(int((end + 12) / grid)):
        x = k * grid
        slow = 1.0 + 0.035 * math.cos(2 * math.pi * ((x % 16) / 16)) # broader where a phrase begins and ends
        for s, _, _ in sections[1:] + [(end, 0, "")]:
            if 0 <= s - x < 2: # and before each section
                slow += (0.10 if s < end else 0.28) * (1 - (s - x) / 2)
        sway = 0.97 * sway + 0.03 * rng.gauss(0, 0.05)
        clock += grid * base * (slow + sway) * (1.6 if x >= end else 1.0)
        times.append(clock)

    def seconds(pulse):
        if style == "jazz": # swung eighths: the off-beat late
            whole, part = math.floor(pulse), pulse - math.floor(pulse)
            if abs(part - 0.5) < 0.01:
                pulse = whole + 0.61
        x = max(0.0, pulse) / grid
        k = min(int(x), len(times) - 2)
        return times[k] + (x - k) * (times[k + 1] - times[k])

    offset = max(0.0, -min(s for s, *_ in notes)) * base + 0.5
    events = []
    level = {"ambient": 52, "jazz": 60, "classical": 62}[style]
    last = {}
    for s, d, p, w in sorted(notes):
        start = seconds(s) + offset + rng.gauss(0, 0.006) + (0.0 if w >= 0.82 else 0.008)
        stop = max(start + 0.08, seconds(s + d * (0.97 if style != "jazz" or d > 0.6 else 0.85)) + offset)
        velocity = int(min(112, max(12, level * w + rng.gauss(0, 2.2) + 0.10 * (p - 66))))
        if p in last and last[p][1] > start - 0.03: # the same key again: let go of it first
            if start - last[p][0] < 0.09:
                continue
            events[last[p][2]] = (max(last[p][0] + 0.05, start - 0.03), 0x80, p, 0)
        events.append((max(0.0, start), 0x90, p, velocity))
        events.append((stop, 0x80, p, 0))
        last[p] = (start, stop, len(events) - 1)
    changes = sorted(set(pedals))
    for i, x in enumerate(changes): # the pedal: up as the harmony changes, down again once it has sounded
        t = seconds(x) + offset
        events.append((max(0.0, t - 0.01), 0xB0, 64, 0))
        events.append((t + 0.11, 0xB0, 64, 127 if style != "jazz" else 90))
    events.append((seconds(end + 7) + offset, 0xB0, 64, 0))
    return sorted(events, key=lambda e: (e[0], e[1] != 0x80)), [(seconds(s) + offset, k) for s, _, k in sections]


def write_midi(path, events, title):
    def number(value):
        out = [value & 127]
        while value > 127:
            value >>= 7
            out.append(value & 127 | 128)
        return bytes(out[::-1])

    name = title.encode("latin-1", "replace")
    body, tick = b"\x00\xff\x03" + number(len(name)) + name + b"\x00\xff\x51\x03" + (500000).to_bytes(3, "big"), 0
    for t, status, a, b in events:
        now = max(tick, round(t * 2 * PPQ))
        body += number(now - tick) + bytes((status, a, b))
        tick = now
    body += b"\x00\xff\x2f\x00"
    open(path, "wb").write(b"MThd" + struct.pack(">IHHH", 6, 0, 1, PPQ) + b"MTrk" + struct.pack(">I", len(body)) + body)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("theme")
    p.add_argument("--style", choices=list(FORMS), default="ambient")
    p.add_argument("--bars", default="0:8")
    p.add_argument("--pulse", type=float, default=1.0)
    p.add_argument("--pickup", type=float, default=0.0)
    p.add_argument("--melody-track", type=int)
    p.add_argument("--seed", type=int, default=1)
    p.add_argument("--out", default="autopilot.mid")
    a = p.parse_args()
    notes, tempos = read_midi(a.theme)
    theme = analyse(notes, tempos, tuple(int(x) for x in a.bars.split(":")), a.pulse, a.pickup, melody_track=a.melody_track)
    print("key", NAMES[theme["key"][0]], theme["key"][1], "| pulse %.2f s | melody %d notes" % (theme["seconds"], len(theme["melody"])))
    for bar in range(theme["pulses"] // 4):
        print("  bar %d:" % (bar + 1), " ".join(NAMES[r] + q for r, q in theme["chords"][bar * 4:bar * 4 + 4]))
    events, sections = compose(theme, a.style, a.seed)
    write_midi(a.out, events, "Autopilot (%s) on %s" % (a.style, a.theme.split("/")[-1]))
    print("%s: %d notes, %.0f s" % (a.out, sum(e[1] == 0x90 for e in events), events[-1][0]))


if __name__ == "__main__":
    main()
