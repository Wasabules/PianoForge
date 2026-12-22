// SPDX-License-Identifier: AGPL-3.0-or-later

// A MIDI file (or a take) rendered to a WAV file with the piano as the page has it set, away from the page and from the
// sound: a second instance of the module, faster than the piece plays. As the application's export
// (app/src/OfflineRender.cpp): then the strings' end and the room's or the reverb's tail; the loudest moment at -1 dB,
// or the volume heard, through the limiter.
import { Host } from './host.js';
import { WavFile } from './take.js';

const FULL_LEVEL = 10 ** (-1 / 20);
const BLOCK = 1024;

self.onmessage = ({ data: job }) => {
  try {
    const host = new Host(job.wasm, job.rate);
    const profile = host.loadProfile(job.profile);
    if (!profile.ok) throw new Error(profile.error);
    for (const c of job.commands) host.command(c);
    if (job.fullLevel) {
      host.command({ type: 'volume', db: 0 });
      host.command({ type: 'limiter', on: false });
    }
    const midi = host.loadMidi(job.midi);
    if (!midi.ok) throw new Error(midi.error);
    for (const c of job.player ?? []) host.command(c);
    host.command({ type: 'midiLoop', on: false });
    host.command({ type: 'midiPlay' });
    const speed = job.speed ?? 1;
    const total = Math.ceil((midi.length / speed + host.pf.pf_tail_seconds()) * job.rate);
    const wav = new WavFile(job.rate);
    const kept = []; // at full level, the gain is known at the end only
    let peak = 0, told = 0;
    for (let at = 0; at < total;) {
      // Half a second at a time.
      const samples = new Float32Array(2 * Math.min(total - at, 22 * BLOCK));
      for (let i = 0; i < samples.length / 2;) {
        const n = Math.min(BLOCK, samples.length / 2 - i);
        host.render(n);
        for (let k = 0; k < n; k++) {
          const l = host.left[k], r = host.right[k];
          samples[2 * (i + k)] = l;
          samples[2 * (i + k) + 1] = r;
          peak = Math.max(peak, Math.abs(l), Math.abs(r));
        }
        i += n;
      }
      at += samples.length / 2;
      if (job.fullLevel) kept.push(samples); else wav.add(samples);
      if (Date.now() - told > 100) {
        told = Date.now();
        self.postMessage({ type: 'progress', fraction: at / total });
      }
    }
    const gain = peak > 0 ? FULL_LEVEL / peak : 1;
    while (kept.length) wav.add(kept.shift(), gain);
    self.postMessage({ type: 'done', file: wav.finish(), seconds: total / job.rate, peak: job.fullLevel ? peak * gain : peak });
  } catch (error) {
    self.postMessage({ type: 'error', message: error.message || String(error) });
  }
};
