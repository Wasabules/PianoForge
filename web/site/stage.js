// SPDX-License-Identifier: AGPL-3.0-or-later

// The piano in 3D as the page sees it: a canvas given to the worker that draws on it (stage-worker.js), and what that one must be
// told. Nothing of it is asked for before it is wanted: some 0.8 MB, then seconds of the graphics card's compiler the first
// time (the browser keeps what it made).

/** The moods, by their numbers (the stage's: engine/include/pianoforge/stage_mood.hpp, kStageMoodNames). */
export const MOODS = ['Glass', 'Water', 'Fire', 'Nature', 'Cosmos', 'Storm', 'Ice', 'Gold', 'Neon', 'Blossom',
  'Summer sky', 'Festival', 'Comet', 'Tide', 'Magic', 'Aura', 'Concert', 'Tiles'];
/** The hands, as numbers of the stage's look. */
export const HANDS = [
  { name: 'None', look: { hands: 0, flesh: 0 } },
  { name: 'Glass', look: { hands: 40, flesh: 0 } },
  { name: 'Skin', look: { hands: 100, flesh: 1, skin: 25 } },
];
/** What a hand does that has nothing to play while the other one goes on: how long it waits at its side, in seconds (a longer rest, and
 *  it leaves; pf::StageLook::handsIdle). */
export const IDLE = [
  { name: 'Waits, then leaves', seconds: 6 },
  { name: 'Waits at its side', seconds: 100 },
  { name: 'Leaves', seconds: 0 },
];
const MOST = 1920; // the widest picture drawn, whatever the screen

export class Stage {
  /** Into `place`, an element. `on(message)`: what it says of itself (state, pace, started). */
  constructor(place, look, on) {
    this.place = place;
    this.canvas = document.createElement('canvas');
    this.canvas.setAttribute('aria-label', 'The piano in 3D');
    place.replaceChildren(this.canvas);
    this.worker = new Worker('stage-worker.js', { type: 'module' });
    this.worker.onmessage = ({ data }) => on(data);
    // (without a message, it is the worker's own files that did not arrive)
    this.worker.onerror = (e) => on({ type: 'state', state: 'wrong', message: e.message || 'its program did not load', again: !e.message });
    const canvas = this.canvas.transferControlToOffscreen();
    this.worker.postMessage({ type: 'start', canvas, ...this.size(), look, measure: true }, [canvas]);
    this.watching = new ResizeObserver(() => this.worker.postMessage({ type: 'size', ...this.size() }));
    this.watching.observe(place);
  }

  size() {
    const box = this.place.getBoundingClientRect(), fine = Math.min(window.devicePixelRatio || 1, 2);
    const width = Math.max(320, box.width * fine), height = Math.max(180, box.height * fine), much = Math.min(1, MOST / width);
    return { width: Math.round(width * much), height: Math.round(height * much) };
  }

  setLook(look) { this.worker.postMessage({ type: 'look', look }); }

  /** The sound it goes with: the worklet's end of a channel, for it to speak on; and by how much what is heard is late. */
  listenTo(node, rate) {
    const { port1, port2 } = new MessageChannel();
    this.worker.postMessage({ type: 'sound', port: port1, rate }, [port1]);
    node.port.postMessage({ type: 'stage', port: port2 }, [port2]);
  }

  setLatency(seconds) { this.worker.postMessage({ type: 'latency', seconds }); }

  /** What the browser says of its output (AudioContext.getOutputTimestamp), a few times a second: the picture keeps to it. */
  hear({ contextTime, performanceTime } = {}) {
    if (contextTime > 0 && performanceTime > 0)
      this.worker.postMessage({ type: 'heard', origin: performance.timeOrigin + performanceTime - 1000 * contextTime });
  }

  /** The page's commands to the sound, of which it takes what changes the music to come. */
  follow(command) {
    switch (command.type) {
      case 'midiFile': this.worker.postMessage({ type: 'midi', bytes: command.bytes }); break;
      case 'midiClose': this.worker.postMessage({ type: 'midi' }); break;
      case 'midiPart': this.worker.postMessage({ type: 'part', part: command.part, on: command.on }); break;
      case 'midiTranspose': this.setLook({ transpose: command.semitones }); break;
      default: break;
    }
  }

  close() {
    this.watching.disconnect();
    this.worker.terminate();
    this.place.replaceChildren();
  }
}
