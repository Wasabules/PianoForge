// SPDX-License-Identifier: AGPL-3.0-or-later

// What was played, kept to the sample, and the files made of it: a take is never lost (app/src/TakeRecorder.h, the same
// rules). No page here: tested alone (web/tests).
const PEDALS = [64, 66, 67];

export class TakeLog {
  constructor(sampleRate = 44100) { this.clear(sampleRate); }
  clear(sampleRate) {
    this.rate = sampleRate;
    this.events = []; // { frame, status, data1, data2 }, ascending
  }
  /** Events as the worklet sends them: frame, status, data1, data2, frame, ... */
  add(flat) {
    for (let i = 0; i + 3 < flat.length; i += 4)
      this.events.push({ frame: flat[i], status: flat[i + 1] & 0xf0, data1: flat[i + 2], data2: flat[i + 3] });
  }

  /** The pedals down before event `first`, stated again at a take's start. */
  pedalsBefore(first) {
    const value = {};
    for (let i = 0; i < first; i++) if (this.events[i].status === 0xb0) value[this.events[i].data1] = this.events[i].data2;
    return PEDALS.filter((cc) => value[cc] > 0).map((cc) => ({ frame: 0, status: 0xb0, data1: cc, data2: value[cc] }));
  }

  /** What was played after the last silence of `gap` seconds, from `lead` seconds before it; `before`: only what came
   *  before that frame (a gesture left out), what is still down there released there. Null: nothing played. */
  last(before = Infinity, gap = 10, lead = 0.2) {
    const { events, rate } = this;
    let end = events.length;
    while (end > 0 && events[end - 1].frame >= before) end--;
    if (end === 0) return null;
    let first = end - 1;
    while (first > 0 && events[first].frame - events[first - 1].frame < gap * rate) first--;
    const start = Math.max(0, events[first].frame - Math.round(lead * rate));
    const kept = this.pedalsBefore(first);
    const keys = new Set(), pedals = new Map(kept.map((e) => [e.data1, e.data2]));
    for (let i = first; i < end; i++) {
      const e = { ...events[i], frame: events[i].frame - start };
      kept.push(e);
      if (e.status === 0x90 && e.data2 > 0) keys.add(e.data1);
      else if (e.status === 0x80 || e.status === 0x90) keys.delete(e.data1);
      else if (e.status === 0xb0) pedals.set(e.data1, e.data2);
    }
    if (end < events.length) {
      const at = Math.max(kept[kept.length - 1].frame, before - start);
      for (const key of keys) kept.push({ frame: at, status: 0x80, data1: key, data2: 0 });
      for (const cc of PEDALS) if (pedals.get(cc) > 0) kept.push({ frame: at, status: 0xb0, data1: cc, data2: 0 });
    }
    const length = kept[kept.length - 1].frame;
    return { rate, events: kept, frames: length + rate, seconds: length / rate, notes: countNotes(kept) };
  }

  /** The events from frame `from` to `to`, against `from`: the MIDI of a recording, aligned with its sound. */
  span(from, to) {
    const first = this.events.findIndex((e) => e.frame >= from);
    const before = first < 0 ? this.events.length : first;
    const kept = [...this.pedalsBefore(before),
      ...this.events.slice(before).filter((e) => e.frame < to).map((e) => ({ ...e, frame: e.frame - from }))];
    return { rate: this.rate, events: kept, frames: to - from, seconds: (to - from) / this.rate, notes: countNotes(kept) };
  }
}

const countNotes = (events) => events.filter((e) => e.status === 0x90 && e.data2 > 0).length;

/** A take as a standard MIDI file with one tick per sample (120 BPM, half the rate per quarter note): rendered again,
 *  it gives the sound that was heard. */
export function midiFile(take) {
  const fast = take.rate > 65534; // (a file holds at most 32767 ticks per quarter note)
  const track = [];
  const number = (v) => { // a variable-length quantity
    const bytes = [v & 0x7f];
    for (let rest = Math.floor(v / 128); rest > 0; rest = Math.floor(rest / 128)) bytes.unshift((rest & 0x7f) | 0x80);
    track.push(...bytes);
  };
  const tempo = fast ? 250000 : 500000;
  track.push(0, 0xff, 0x51, 3, (tempo >> 16) & 0xff, (tempo >> 8) & 0xff, tempo & 0xff);
  const text = `PianoForge take, sample rate ${take.rate} Hz, velocities after the velocity curve`;
  track.push(0, 0xff, 1);
  number(text.length);
  for (const c of text) track.push(c.charCodeAt(0));
  let at = 0;
  for (const e of take.events) {
    number(Math.max(0, e.frame - at));
    track.push(e.status, e.data1, e.data2);
    at = Math.max(at, e.frame);
  }
  number(Math.max(0, Math.round(take.frames) - at));
  track.push(0xff, 0x2f, 0);
  const out = new Uint8Array(22 + track.length), view = new DataView(out.buffer);
  out.set([0x4d, 0x54, 0x68, 0x64]); // MThd
  view.setUint32(4, 6);
  view.setUint16(8, 0);
  view.setUint16(10, 1);
  view.setUint16(12, Math.round(take.rate / (fast ? 4 : 2)));
  out.set([0x4d, 0x54, 0x72, 0x6b], 14); // MTrk
  view.setUint32(18, track.length);
  out.set(track, 22);
  return out;
}

/** Interleaved stereo samples as 24-bit integers, times `gain`. */
export function pcm24(samples, gain = 1) {
  const out = new Uint8Array(3 * samples.length);
  for (let i = 0, at = 0; i < samples.length; i++, at += 3) {
    const v = Math.max(-8388608, Math.min(8388607, Math.round(samples[i] * gain * 8388608)));
    out[at] = v & 0xff;
    out[at + 1] = (v >> 8) & 0xff;
    out[at + 2] = (v >> 16) & 0xff;
  }
  return out;
}

/** The header of a 24-bit stereo WAV file of `frames` frames. */
export function wavHeader(rate, frames) {
  const bytes = 6 * frames, out = new DataView(new ArrayBuffer(44));
  const tag = (at, text) => { for (let i = 0; i < 4; i++) out.setUint8(at + i, text.charCodeAt(i)); };
  tag(0, 'RIFF');
  out.setUint32(4, 36 + bytes, true);
  tag(8, 'WAVE');
  tag(12, 'fmt ');
  out.setUint32(16, 16, true);
  out.setUint16(20, 1, true); // PCM
  out.setUint16(22, 2, true);
  out.setUint32(24, rate, true);
  out.setUint32(28, 6 * rate, true);
  out.setUint16(32, 6, true);
  out.setUint16(34, 24, true);
  tag(36, 'data');
  out.setUint32(40, bytes, true);
  return new Uint8Array(out.buffer);
}

/** A sound being gathered as a WAV file: its samples leave the page's memory for the browser's (a Blob) as they come. */
export class WavFile {
  constructor(rate) { this.rate = rate; this.parts = []; this.blobs = []; this.frames = 0; }
  add(samples, gain = 1) {
    this.parts.push(pcm24(samples, gain));
    this.frames += samples.length / 2;
    if (this.parts.length >= 40) this.blobs.push(new Blob(this.parts.splice(0)));
  }
  /** The file, its first `frames` frames only. */
  finish(frames = this.frames) {
    const kept = Math.min(frames, this.frames);
    const sound = new Blob([...this.blobs, ...this.parts]).slice(0, 6 * kept);
    return new Blob([wavHeader(this.rate, kept), sound], { type: 'audio/wav' });
  }
}
