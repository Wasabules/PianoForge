// SPDX-License-Identifier: AGPL-3.0-or-later

// The engine runs here, on the browser's audio thread, away from the page: the interface cannot make it stutter.
// The module (pianoforge.wasm, built from web/src/exports.cpp) comes in the processor's options; the profile
// arrives later as bytes, from the page (which keeps it in the browser: it is never uploaded); so does a MIDI file,
// which plays here to the sample (the lab's sequence player).
//
// What reaches the engine goes back to the page with its position to the sample (a take can then always be saved),
// and so does the sound while it is recorded, half a second at a time. Positions are the audio context's frames.
import { Host } from './host.js';
import { Recording } from './recording.js';

const INFO_HZ = 30;

class PianoForgeProcessor extends AudioWorkletProcessor {
  constructor(options) {
    super();
    try {
      this.host = new Host(options.processorOptions.wasm, sampleRate);
    } catch (error) {
      this.port.postMessage({ type: 'error', message: String(error) });
      return;
    }
    this.untilInfo = 0;
    this.peak = 0;
    this.played = [];           // since the last information sent: frame, status, data1, data2, ...
    this.recording = null;
    this.gesturesOn = false;
    this.learning = false;
    this.lastKey = { seconds: 0, frame: 0 }; // a MIDI key's time on the page's clock, and the frame it came at
    this.stage = null;          // the piano in 3D's end of a channel: what is played, and where the music is
    this.stageEvents = [];
    this.untilStage = 0;
    this.speed = 1;
    this.struck = []; // the same of the last keys struck: where a gesture's first note is in the sound
    this.port.onmessage = ({ data }) => this.command(data);
    this.port.postMessage({ type: 'ready', sampleRate });
  }

  /** The keys the MIDI file has sounding (for the keyboard's display). */
  fileKeys() {
    const { pf } = this.host;
    const keys = [];
    for (let key = 21; key <= 108; key++) if (pf.pf_midi_sounding(key) > 0) keys.push(key);
    return keys;
  }

  /** A key of a MIDI keyboard (`seconds`: when, on the page's clock): the gesture it may complete. */
  gesture(status, key, velocity, seconds) {
    const { pf } = this.host;
    const type = status & 0xf0;
    if (type !== 0x90 && type !== 0x80) return;
    this.lastKey = { seconds, frame: currentFrame };
    const down = type === 0x90 && velocity > 0;
    if (down) {
      this.struck.push(this.lastKey);
      if (this.struck.length > 16) this.struck.shift();
    }
    const action = pf.pf_gesture_note(key, down ? 1 : 0, seconds);
    if (action < 0 || !this.gesturesOn) return;
    // Where its first note reached the engine, a little before: a recording or a take ends there. The frame it came at,
    // not one worked out from its time: on a busy page the messages come later than they were played, unevenly.
    const start = pf.pf_gesture_start();
    const first = this.struck.find((k) => k.seconds >= start - 1e-6) ?? this.lastKey;
    const before = first.frame - Math.round(0.01 * sampleRate);
    this.sendPlayed();
    this.port.postMessage({ type: 'gesture', action, before });
  }

  /** What was played since the last information, before something that needs it. */
  sendPlayed() {
    this.port.postMessage({ type: 'played', played: this.played });
    this.played = [];
  }

  command(c) {
    const { host } = this;
    const { pf } = host;
    switch (c.type) {
      case 'profile': { // decoded here, on the audio thread: the sound pauses meanwhile (the page says so)
        const started = Date.now();
        const result = host.loadProfile(c.bytes);
        this.port.postMessage({ type: 'profile', ms: Date.now() - started, ...result });
        break;
      }
      case 'midi':
        pf.pf_event(c.status, c.data1, c.data2, c.curved ? 1 : 0);
        if (c.seconds !== undefined) this.gesture(c.status, c.data1, c.data2, c.seconds);
        break;
      case 'midiFile': this.port.postMessage({ type: 'midiFile', ...host.loadMidi(c.bytes) }); break;
      case 'gestures': // [text of each action's gesture]
        this.gesturesOn = c.on;
        c.list.forEach((text, action) => host.withBytes(Uint8Array.from(text, (x) => x.charCodeAt(0)), (pointer, length) => {
          pf.pf_gesture_set(action, pointer, length);
          return 0;
        }));
        break;
      case 'gestureLearn':
        this.learning = c.on;
        pf.pf_gesture_learn(c.on ? 1 : 0);
        break;
      case 'record':
        this.recording = new Recording(sampleRate, currentFrame, c.atFirstNote ? currentFrame + Math.round((c.after ?? 0) * sampleRate) : -1);
        break;
      case 'recordStop': {
        const result = this.recording?.stop(c.before ?? Infinity) ?? { frames: 0, start: 0, chunks: [] };
        this.recording = null;
        this.sendPlayed();
        this.sendSound(result.chunks);
        this.port.postMessage({ type: 'recorded', start: result.start, frames: result.frames });
        break;
      }
      case 'stage':
        this.stage = c.port;
        this.untilStage = 0;
        break;
      case 'midiSpeed':
        this.speed = c.factor;
        host.command(c);
        break;
      default: host.command(c); break;
    }
  }

  /** To the piano in 3D: what was struck, as soon as it is; and some thirty times a second, where the music is at the block's end. */
  toStage(frames) {
    this.untilStage -= frames;
    if (this.stageEvents.length === 0 && this.untilStage > 0) return;
    const { pf } = this.host;
    this.untilStage = sampleRate / INFO_HZ;
    this.stage.postMessage({ frame: currentFrame + frames, at: Date.now(), song: pf.pf_midi_position(), speed: this.speed,
      playing: pf.pf_midi_playing() !== 0, events: this.stageEvents });
    this.stageEvents = [];
  }

  sendSound(chunks) {
    for (const chunk of chunks) this.port.postMessage({ type: 'sound', samples: chunk }, [chunk.buffer]);
  }

  process(_inputs, outputs) {
    const { host } = this;
    if (!host) return false;
    const { pf } = host;
    const output = outputs[0];
    const frames = output[0].length;
    host.render(frames);
    const { left, right } = host;
    output[0].set(left);
    if (output[1]) output[1].set(right);
    for (let i = 0; i < frames; i++) {
      const level = Math.max(Math.abs(left[i]), Math.abs(right[i]));
      if (level > this.peak) this.peak = level;
    }
    for (let i = 0, n = pf.pf_event_count(); i < n; i++) {
      const at = 8 * i, frame = currentFrame + host.events.getUint32(at, true);
      const status = host.events.getUint8(at + 4), data1 = host.events.getUint8(at + 5), data2 = host.events.getUint8(at + 6);
      this.played.push(frame, status, data1, data2);
      if (this.stage) this.stageEvents.push(frame, status, data1, data2);
      if ((status & 0xf0) === 0x90 && data2 > 0) this.recording?.note(frame);
    }
    if (this.stage) this.toStage(frames);
    if (this.recording) this.sendSound(this.recording.push(left, right, currentFrame));
    this.untilInfo -= frames;
    if (this.untilInfo <= 0) {
      this.untilInfo = sampleRate / INFO_HZ;
      if (this.learning) {
        const learned = host.text(pf.pf_gesture_learned(this.lastKey.seconds + (currentFrame - this.lastKey.frame) / sampleRate));
        if (learned) {
          this.learning = false;
          this.port.postMessage({ type: 'gestureLearned', text: learned });
        }
      }
      this.port.postMessage({
        type: 'info',
        voices: pf.pf_voices(),
        resonators: pf.pf_resonators(),
        sustain: pf.pf_sustain() !== 0,
        pedalValue: pf.pf_pedal_value(),
        sostenuto: pf.pf_sostenuto() !== 0,
        soft: pf.pf_soft() !== 0,
        lastNote: pf.pf_last_note(),
        lastVelocity: pf.pf_last_velocity(),
        lastLayer: pf.pf_last_layer(),
        peak: this.peak,
        file: { position: pf.pf_midi_position(), playing: pf.pf_midi_playing() !== 0, keys: this.fileKeys() },
        played: this.played,
        recorded: this.recording ? { waiting: this.recording.waiting, seconds: this.recording.seconds } : null,
      });
      this.peak = 0;
      this.played = [];
    }
    return true;
  }
}

registerProcessor('pianoforge', PianoForgeProcessor);
