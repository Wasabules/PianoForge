// SPDX-License-Identifier: AGPL-3.0-or-later

// The module (pianoforge.wasm) and the commands it takes, for its two users: the audio worklet, which plays
// (worklet.js), and the offline render, which exports (render-worker.js). The same commands to both: an export sounds
// as the page does.
export class Host {
  constructor(wasm, sampleRate) {
    const module = new WebAssembly.Module(wasm);
    // The only import: the memory grew (the views of it are made again whenever the buffer changes).
    this.pf = new WebAssembly.Instance(module, { env: { emscripten_notify_memory_growth() {} } }).exports;
    this.pf._initialize?.();
    this.pf.pf_init(sampleRate);
  }

  /** A C string of the module's memory (ASCII). */
  text(pointer) {
    const bytes = new Uint8Array(this.pf.memory.buffer, pointer);
    let s = '';
    for (let i = 0; bytes[i] !== 0 && i < 1000; i++) s += String.fromCharCode(bytes[i]);
    return s;
  }

  /** Copies bytes into the module's memory, runs `use(pointer, length)`, frees them. */
  withBytes(bytes, use) {
    const { pf } = this;
    const data = new Uint8Array(bytes);
    const pointer = pf.pf_alloc(Math.max(1, data.length));
    if (pointer === 0) return -1;
    new Uint8Array(pf.memory.buffer, pointer, data.length).set(data);
    const status = use(pointer, data.length);
    pf.pf_free(pointer);
    return status;
  }

  loadProfile(bytes) {
    const { pf } = this;
    const status = this.withBytes(bytes, (pointer, length) => pf.pf_load_profile(pointer, length));
    return status === 0
      ? { ok: true, notes: pf.pf_profile_notes(), layers: pf.pf_profile_layers() }
      : { ok: false, error: status < 0 ? 'out of memory for the profile' : this.text(pf.pf_error()) };
  }

  loadMidi(bytes) {
    const { pf } = this;
    const status = this.withBytes(bytes, (pointer, length) => pf.pf_midi_load(pointer, length));
    return status === 0
      ? { ok: true, notes: pf.pf_midi_notes(), tracks: pf.pf_midi_tracks(), length: pf.pf_midi_length(), parts: this.parts() }
      : { ok: false, error: status < 0 ? 'out of memory' : this.text(pf.pf_error()) };
  }

  /** The parts of the MIDI file (its instruments) and whether each plays. */
  parts() {
    const { pf } = this;
    const list = [];
    for (let i = 0; i < pf.pf_midi_parts(); i++) {
      list.push({ name: this.text(pf.pf_midi_part_name(i)), instrument: this.text(pf.pf_midi_part_instrument(i)),
        track: pf.pf_midi_part_track(i), channel: pf.pf_midi_part_channel(i), notes: pf.pf_midi_part_notes(i),
        enabled: pf.pf_midi_part_enabled(i) !== 0 });
    }
    return list;
  }

  /** The reverb's impulse response: one or two Float32Array, at the engine's rate (none: no reverb). */
  loadImpulse(channels) {
    const { pf } = this;
    if (!channels?.length) { pf.pf_reverb_load(0, 0, 0); return true; }
    const frames = channels[0].length;
    const both = new Float32Array(frames * channels.length);
    channels.forEach((x, c) => both.set(x, c * frames));
    return this.withBytes(both.buffer, (pointer) => {
      pf.pf_reverb_load(pointer, channels.length > 1 ? pointer + 4 * frames : 0, frames);
      return 0;
    }) === 0;
  }

  /** The commands that set the sound and the file player; false for one that is none of these. */
  command(c) {
    const { pf } = this;
    switch (c.type) {
      case 'midiClose': pf.pf_midi_close(); return true;
      case 'midiPlay': pf.pf_midi_play(); return true;
      case 'midiPause': pf.pf_midi_pause(); return true;
      case 'midiStop': pf.pf_midi_stop(); return true;
      case 'midiSeek': pf.pf_midi_seek(c.seconds); return true;
      case 'midiSpeed': pf.pf_midi_speed(c.factor); return true;
      case 'midiLoop': pf.pf_midi_loop(c.on ? 1 : 0); return true;
      case 'midiPart': pf.pf_midi_set_part(c.part, c.on ? 1 : 0); return true;
      case 'midiTranspose': pf.pf_midi_transpose(c.semitones); return true;
      case 'allSoundOff': pf.pf_all_sound_off(); return true;
      case 'volume': pf.pf_set_volume_db(c.db); return true;
      case 'limiter': pf.pf_set_limiter(c.on ? 1 : 0); return true;
      case 'option': pf.pf_set_option(c.option, c.on ? 1 : 0); return true;
      case 'sympathetic': pf.pf_set_sympathetic_db(c.db); return true;
      case 'unison': pf.pf_set_unison(c.spread); return true;
      case 'absorption': pf.pf_set_restrike_absorption(c.share); return true;
      case 'voicing': pf.pf_set_voicing(c.bass, c.middle, c.treble, c.velocity, c.corner); return true;
      case 'touch': pf.pf_set_touch(c.dynamicRange, c.sustain, c.dampers, c.attackDb, c.attackMs, c.lid); return true;
      case 'tone': pf.pf_set_tone(c.bass, c.presence, c.air); return true;
      case 'impulse': this.loadImpulse(c.channels); return true;
      case 'reverb': pf.pf_set_reverb(c.on ? 1 : 0, c.wetDb, c.dryDb); return true;
      case 'tuning': pf.pf_set_tuning(c.a4, c.temperament, c.root); return true;
      case 'room': pf.pf_set_room(c.on ? 1 : 0, c.levelDb, c.size, c.decay, c.brightness, c.distance, c.keepLoudness ? 1 : 0, c.width,
                                  c.headphones ? 1 : 0); return true;
      case 'curve': pf.pf_set_velocity_curve(c.inputMin, c.inputMax, ...c.points); return true;
      default: return false;
    }
  }

  /** Renders `frames` (at most 1024): the views of both sides, good until the next call. */
  render(frames) {
    const { pf } = this;
    pf.pf_render(frames);
    if (this.buffer !== pf.memory.buffer || this.frames !== frames) {
      this.buffer = pf.memory.buffer;
      this.frames = frames;
      this.left = new Float32Array(this.buffer, pf.pf_left(), frames);
      this.right = new Float32Array(this.buffer, pf.pf_right(), frames);
      this.events = new DataView(this.buffer, pf.pf_events(), 8 * 4608);
    }
  }
}
