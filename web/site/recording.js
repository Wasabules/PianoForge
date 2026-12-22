// SPDX-License-Identifier: AGPL-3.0-or-later

// A recording of what is heard, on the audio thread, as the application's (app/src/LiveRecorder.h): from now, or from
// the first note, a quarter of a second before it (no silence before the music, its first attack whole). No Web Audio
// here: tested alone (web/tests).
export const PREROLL_SECONDS = 0.25;
const CHUNK_SECONDS = 0.5;

export class Recording {
  /** From frame `now`; `notesFrom` >= 0: armed, it starts with the first note at that frame or after. */
  constructor(sampleRate, now, notesFrom = -1) {
    this.rate = sampleRate;
    this.start = now;
    this.waiting = notesFrom >= 0;
    this.notesFrom = notesFrom;
    this.from = this.waiting ? Infinity : now; // the first frame kept
    this.chunk = new Float32Array(2 * Math.round(CHUNK_SECONDS * sampleRate));
    this.filled = 0;  // samples in `chunk` (two per frame)
    this.sent = 0;    // frames given away in whole chunks
    // While waiting: the last moments heard, in a ring (the pre-roll, and the block a note falls in).
    this.ring = this.waiting ? new Float32Array(2 * (Math.round(PREROLL_SECONDS * sampleRate) + 2048)) : null;
    this.end = now;   // the frame after the last one heard
  }

  get seconds() { return (this.sent + this.filled / 2) / this.rate; }

  /** A note reaches the engine at `frame`, in the block about to be pushed. */
  note(frame) {
    if (!this.waiting || frame < this.notesFrom) return;
    this.waiting = false;
    this.from = Math.max(this.start, frame - Math.round(PREROLL_SECONDS * this.rate));
    this.start = this.from;
  }

  /** A block heard, `frame` its first frame: the whole chunks ready to leave (interleaved, left then right). */
  push(left, right, frame) {
    const out = [];
    const n = left.length;
    if (this.ring) {
      const { ring } = this, frames = ring.length / 2;
      if (!this.waiting) { // the note came: what was kept before this block first
        for (let f = this.from; f < frame; f++) this.write(ring[2 * (f % frames)], ring[2 * (f % frames) + 1], out);
        this.ring = null;
      } else {
        for (let i = 0; i < n; i++) {
          const at = 2 * ((frame + i) % frames);
          ring[at] = left[i];
          ring[at + 1] = right[i];
        }
      }
    }
    if (!this.waiting)
      for (let i = Math.max(0, this.from - frame); i < n; i++) this.write(left[i], right[i], out);
    this.end = frame + n;
    return out;
  }

  write(l, r, out) {
    this.chunk[this.filled++] = l;
    this.chunk[this.filled++] = r;
    if (this.filled === this.chunk.length) {
      out.push(this.chunk);
      this.sent += this.filled / 2;
      this.chunk = new Float32Array(this.chunk.length);
      this.filled = 0;
    }
  }

  /** The end, or at frame `before` when that is earlier (a gesture's notes left out): what remains to send, where the
   *  recording starts and how many frames of the sound sent are its own. */
  stop(before = Infinity) {
    if (this.waiting) return { start: this.start, frames: 0, chunks: [] };
    const frames = Math.max(0, Math.min(this.end, before) - this.start);
    return { start: this.start, frames, chunks: this.filled ? [this.chunk.slice(0, this.filled)] : [] };
  }
}
