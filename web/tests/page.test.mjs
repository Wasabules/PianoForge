// SPDX-License-Identifier: AGPL-3.0-or-later

// The page's logic without a browser, and the module as the page uses it (no profile needed: silence is enough to see
// the events go through). Run by the WebAssembly build's ctest, or: node --test web/tests/page.test.mjs
import assert from 'node:assert/strict';
import fs from 'node:fs';
import test from 'node:test';

import { Host } from '../site/host.js';
import { Recording } from '../site/recording.js';
import { GESTURE_ACTIONS, SLIDERS, SOUND, describeGesture, engineCommands, presetControls, unknownKeys } from '../site/sound.js';
import { HANDS, IDLE, MOODS } from '../site/stage.js';
import { HeardClock } from '../site/stage-clock.js';
import { TakeLog, WavFile, midiFile, pcm24 } from '../site/take.js';

const site = new URL('../site/', import.meta.url);
const wasm = (name) => fs.readFileSync(new URL(name, site));
const instrument = JSON.parse(fs.readFileSync(new URL('instrument.json', site), 'utf8'));
const RATE = 44100;

test('every factory preset is understood, and stays within the sliders', () => {
  assert.equal(instrument.presets.length, 10);
  for (const preset of instrument.presets) {
    assert.deepEqual(unknownKeys(preset), [], preset.name);
    const values = presetControls(preset);
    for (const c of SLIDERS) {
      const v = values[c.id];
      assert.ok(v >= c.min && v <= c.max, `${preset.name}: ${c.id} ${v}`);
      const steps = (v - c.min) / c.step; // a value between two steps would be moved by the slider: "modified" at once
      assert.ok(Math.abs(steps - Math.round(steps)) < 1e-6, `${preset.name}: ${c.id} ${v} between two steps`);
    }
    assert.ok(instrument.rooms[Number(values.roomPreset)] && instrument.positions[Number(values.roomPosition)]);
    assert.equal(values.roomDistance, instrument.positions[Number(values.roomPosition)].distance, preset.name);
  }
});

test('the defaults here are the engine\'s', () => {
  const d = instrument.defaults, value = Object.fromEntries(SOUND.map((c) => [c.key, c.choice ? Number(c.value) : c.value / (c.scale ?? 1)]));
  assert.equal(value.restrikeAbsorption, d.restrikeAbsorption);
  assert.equal(value.voicingVelocity, d.voicingVelocity);
  assert.equal(value.voicingCorner, d.voicingCorner);
  assert.equal(value.attackSoftMs, d.attackSoftMs);
  assert.equal(value.roomPreset, d.room);
  assert.equal(value.roomPosition, d.position);
});

const pageSettings = (preset) => {
  const v = presetControls(preset);
  return { volume: 0, room: { ...instrument.rooms[Number(v.roomPreset)], on: v.roomOn, levelDb: v.roomLevel, distance: v.roomDistance, keepLoudness: v.roomKeep, headphones: false },
    options: [0, 1, 2, 3, 4, 5].map((i) => v['option' + i]), sympathetic: v.sympathetic, unison: v.unison, absorption: v.absorption,
    a4: 440, temperament: 0, temperamentRoot: 0, curveMax: 127, reverbOn: v.reverbOn, controls: Object.fromEntries(SLIDERS.map((c) => [c.id, v[c.id]])) };
};

test('both modules take every command, and carry the same functions', () => {
  const functions = ['pianoforge.wasm', 'pianoforge-relaxed.wasm'].map((name) => {
    const host = new Host(wasm(name), RATE);
    for (const preset of instrument.presets)
      for (const c of engineCommands(pageSettings(preset))) {
        assert.ok(host.command(c), c.type);
        for (const [k, v] of Object.entries(c)) assert.ok(v !== undefined && !Number.isNaN(v), `${preset.name}: ${c.type}.${k}`);
      }
    host.render(128);
    return Object.keys(host.pf).sort();
  });
  assert.deepEqual(functions[0], functions[1]);
});

const log = (events) => { const l = new TakeLog(RATE); l.add(events.flat()); return l; };

/** What the module plays of a MIDI file: [frame, status, data1, data2]. */
function played(bytes, seconds) {
  const host = new Host(wasm('pianoforge.wasm'), RATE);
  const midi = host.loadMidi(bytes);
  assert.ok(midi.ok, midi.error);
  host.command({ type: 'midiPlay' });
  const out = [];
  for (let frame = 0; frame < seconds * RATE; frame += 128) {
    host.render(128);
    for (let i = 0; i < host.pf.pf_event_count(); i++)
      out.push([frame + host.events.getUint32(8 * i, true), ...[4, 5, 6].map((b) => host.events.getUint8(8 * i + b))]);
  }
  return out;
}

test('a take: since the last long silence, its pedal stated again, read back to the sample', () => {
  const at = (s) => Math.round(s * RATE);
  const events = [
    [at(1), 0x90, 40, 80], [at(1.5), 0x80, 40, 0], [at(2), 0xb0, 64, 100], // then 12 s of silence, the pedal down
    [at(14), 0x90, 60, 64], [at(14) + 1, 0x90, 64, 70], [at(14.5), 0x90, 60, 90], [at(15), 0x80, 60, 0], [at(15.25), 0x80, 64, 0], [at(16), 0xb0, 64, 0],
  ];
  const take = log(events).last();
  assert.equal(take.notes, 3);
  const start = at(14) - Math.round(0.2 * RATE);
  const expected = [[0, 0xb0, 64, 100], ...events.slice(3).map(([f, ...m]) => [f - start, ...m])];
  assert.deepEqual(take.events.map((e) => [e.frame, e.status, e.data1, e.data2]), expected);
  assert.deepEqual(played(midiFile(take), 2.5).filter(([, s]) => (s & 0xf0) === 0x90), expected.filter(([, s]) => s === 0x90));
  assert.equal(log([]).last(), null);
});

test('a take saved by a gesture leaves it out, and lets go of what was down', () => {
  const l = log([[1000, 0xb0, 64, 127], [2000, 0x90, 60, 64], [50000, 0x90, 108, 90], [55000, 0x80, 108, 0], [58000, 0x90, 108, 90]]);
  const take = l.last(49559);
  assert.equal(take.notes, 1);
  assert.ok(!take.events.some((e) => e.data1 === 108));
  assert.deepEqual(take.events.slice(-2).map((e) => [e.status, e.data1, e.data2]), [[0x80, 60, 0], [0xb0, 64, 0]]);
});

test('a recording\'s MIDI is aligned with its sound', () => {
  const l = log([[100, 0xb0, 64, 90], [5000, 0x90, 60, 64], [9000, 0x80, 60, 0], [20000, 0x90, 62, 64]]);
  const span = l.span(4000, 12000);
  assert.deepEqual(span.events.map((e) => [e.frame, e.status, e.data1]), [[0, 0xb0, 64], [1000, 0x90, 60], [5000, 0x80, 60]]);
  assert.equal(span.notes, 1);
});

/** Records a sound whose samples say their frame, in blocks of 128, `notes` at these frames. */
function record({ from = 0, armedAt = -1, notes = [], until, before }) {
  const r = new Recording(RATE, from, armedAt);
  const chunks = [];
  for (let frame = from; frame < until; frame += 128) {
    const left = Float32Array.from({ length: 128 }, (_, i) => frame + i), right = left.map((v) => -v);
    for (const n of notes) if (n >= frame && n < frame + 128) r.note(n);
    chunks.push(...r.push(left, right, frame));
  }
  const end = r.stop(before);
  const all = [...chunks, ...end.chunks].flatMap((c) => [...c]);
  return { ...end, first: all[0], right: all[1], last: all[2 * end.frames - 2], held: all.length / 2, samples: all };
}

test('a recording from now, whole', () => {
  const r = record({ from: 12800, until: 12800 + 128 * 1000 });
  assert.deepEqual([r.start, r.frames, r.first, r.right, r.last], [12800, 128000, 12800, -12800, 12800 + 127999]);
  for (let i = 0; i < r.frames; i++) if (r.samples[2 * i] !== 12800 + i) assert.fail(`a hole at ${i}`);
});

test('a recording armed: a quarter of a second before the first note, not the gesture\'s', () => {
  const note = 60001, start = note - Math.round(0.25 * RATE);
  const r = record({ until: 128 * 900, armedAt: 4410, notes: [2000, note, 70000] });
  assert.deepEqual([r.start, r.first, r.last, r.frames], [start, start, 128 * 900 - 1, 128 * 900 - start]);
  for (let i = 0; i < r.frames; i++) if (r.samples[2 * i] !== start + i) assert.fail(`a hole at ${i}`);
  const early = record({ until: 128 * 200, armedAt: 0, notes: [300] });
  assert.equal(early.start, 0); // no more than there is
  assert.equal(record({ until: 128 * 200, armedAt: 0 }).frames, 0); // no note: nothing
});

test('a recording stopped by a gesture ends before it', () => {
  const r = record({ until: 128 * 1000, before: 100000 });
  assert.equal(r.frames, 100000);
  assert.ok(r.held >= 100000);
});

test('the WAV file: its header, its length cut, 24 bits', async () => {
  assert.deepEqual([...pcm24(Float32Array.of(0, 1, -1, 0.5))], [0, 0, 0, 0xff, 0xff, 0x7f, 0, 0, 0x80, 0, 0, 0x40]);
  const wav = new WavFile(RATE);
  for (let i = 0; i < 100; i++) wav.add(new Float32Array(200).fill(i / 200));
  const file = Buffer.from(await wav.finish(5050).arrayBuffer());
  assert.equal(file.length, 44 + 6 * 5050);
  assert.equal(file.toString('latin1', 0, 4) + file.toString('latin1', 8, 12), 'RIFFWAVE');
  assert.deepEqual([file.readUInt32LE(24), file.readUInt16LE(34), file.readUInt32LE(40)], [RATE, 24, 6 * 5050]);
  assert.equal(file.readIntLE(44 + 6 * 5049, 3), Math.round(0.25 * 8388608)); // the 51st chunk's
});

test('the piano gestures, through the module', () => {
  const host = new Host(wasm('pianoforge.wasm'), RATE), { pf } = host;
  GESTURE_ACTIONS.forEach((a, i) => host.withBytes(Buffer.from(a.fallback), (p, n) => { pf.pf_gesture_set(i, p, n); return 0; }));
  assert.equal(pf.pf_gesture_note(21, 1, 1.0), -1);
  assert.equal(pf.pf_gesture_note(22, 1, 1.02), -1);
  assert.equal(pf.pf_gesture_note(23, 1, 1.04), 0);
  assert.equal(pf.pf_gesture_start(), 1.0);
  for (const key of [21, 22, 23]) pf.pf_gesture_note(key, 0, 1.2);
  pf.pf_gesture_note(108, 1, 3.0);
  pf.pf_gesture_note(108, 0, 3.1);
  assert.equal(pf.pf_gesture_note(108, 1, 3.2), 1);
  pf.pf_gesture_learn(1);
  pf.pf_gesture_note(30, 1, 5.0);
  pf.pf_gesture_note(33, 1, 5.05);
  assert.equal(host.text(pf.pf_gesture_learned(5.2)), '');
  assert.equal(host.text(pf.pf_gesture_learned(5.6)), 'chord:30,33');
  assert.equal(describeGesture('chord:21,22,23'), 'A0 + A#0 + B0 together');
  assert.equal(describeGesture('double:108'), 'C8 twice');
  assert.equal(describeGesture(''), 'none');
});

// The piano in 3D: what the page says of it by number is what the stage means by it.
test('the moods and the hands of the page are the stage\'s', () => {
  const header = fs.readFileSync(new URL('../../engine/include/pianoforge/stage_mood.hpp', import.meta.url), 'utf8');
  const names = [...header.match(/kStageMoodNames\[\] = \{([^}]*)\}/)[1].matchAll(/"([a-z]+)"/g)].map((m) => m[1]);
  assert.deepEqual(MOODS.map((name) => name.toLowerCase().split(' ')[0]), names);
  const exports = fs.readFileSync(new URL('../stage/exports.cpp', import.meta.url), 'utf8');
  for (const hands of HANDS)
    for (const name of Object.keys(hands.look)) assert.ok(exports.includes(`{ "${name}", &pf::StageLook::`), name);
  assert.ok(exports.includes('{ "handsIdle", &pf::StageLook::'), 'a hand at rest');
  const channel = fs.readFileSync(new URL('../../engine/include/pianoforge/stage_channel.hpp', import.meta.url), 'utf8');
  const [, asMade] = channel.match(/handsIdle = (\d+)/);
  assert.equal(IDLE[0].seconds, Number(asMade), 'the first of the list is what the hands do as they are made');
});

/** The module as a worker has it, nothing drawn: Node gives it the few things of a browser that it looks at. */
test('the hands of a piece are reckoned by the module alone', async () => {
  globalThis.self ??= globalThis;
  const fetched = globalThis.fetch;
  globalThis.fetch = async (url) => new Response(fs.readFileSync(new URL(url)), { headers: { 'Content-Type': 'application/wasm' } });
  const { default: create } = await import('../site/stage-module.js');
  const module = await create();
  globalThis.fetch = fetched;
  const notes = new DataView(new ArrayBuffer(24 * 16)); // pf::stage::Note: its start, its end, its key, its force, its hand
  for (let i = 0; i < 16; i++) {
    notes.setFloat64(24 * i, 0.25 * i, true);
    notes.setFloat64(24 * i + 8, 0.25 * i + 0.2, true);
    [60 + i, 80, 1, 0].forEach((v, k) => notes.setUint8(24 * i + 16 + k, v));
  }
  const pointer = module._malloc(notes.byteLength);
  module.HEAPU8.set(new Uint8Array(notes.buffer), pointer);
  assert.ok(module._pfs_plan(pointer, notes.byteLength) > 16 * 40);
});

// The picture in 3D and the sound: which frame is heard at a moment, on a machine so loaded that the worklet is called late.
test('the picture keeps to the sound on a loaded machine', () => {
  const rate = 48000, latency = 0.040, zero = 1e12;
  const heardAt = (at) => ((at - zero) / 1000 - latency) * rate;
  let seed = 7;
  const random = () => (seed = (seed * 16807) % 2147483647) / 2147483647;
  const late = () => (random() < 0.35 ? 60 + 140 * random() : 6 * random()); // ms: a call in three comes long after its time
  const clock = Object.assign(new HeardClock(rate), { latency });
  let worst = 0;
  for (let ms = 0; ms < 20000; ms += 33) {
    const at = Math.round(zero + ms + late());
    clock.fromWorklet((ms / 1000) * rate, at);
    if (ms > 2000) worst = Math.max(worst, Math.abs(clock.frameAt(at) - heardAt(at)) / rate);
  }
  assert.ok(worst < 0.012, `the worklet alone: ${(1000 * worst).toFixed(1)} ms`);
  worst = 0;
  for (let ms = 20000; ms < 30000; ms += 250) { // the browser's own word, which being late does not change
    const at = zero + ms + late();
    clock.fromBrowser(zero + 1000 * latency + 2 * random() - 1, at);
    clock.fromWorklet((ms / 1000) * rate, at);
    if (ms > 21000) worst = Math.max(worst, Math.abs(clock.frameAt(at) - heardAt(at)) / rate);
  }
  assert.ok(worst < 0.002, `the browser's word: ${(1000 * worst).toFixed(1)} ms`);
  clock.fromBrowser(zero + 5000, zero + 31000); // the sound stopped for a while, then taken up: at once
  assert.equal(Math.round(clock.frameAt(zero + 31000) / rate), 26);
});
