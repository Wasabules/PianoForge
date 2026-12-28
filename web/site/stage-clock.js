// SPDX-License-Identifier: AGPL-3.0-or-later

// Which frame of the sound is heard at a given moment: what the picture in 3D must show. All moments are in ms, as Date.now().
//
// Two witnesses. The browser says of itself which instant of the sound left the machine at which moment
// (AudioContext.getOutputTimestamp), true whenever one reads it: followed when there is one. Else the audio worklet says when it made
// which frame, to which the output's latency is added. But a loaded machine calls the worklet late, by tens of ms, then several
// times in a row to catch up: the mean of what it says leans to the late side (the picture was up to 0.2 s behind the sound with
// twice as many programs working as there are processors). Of a second's, the one a third of the way from the earliest is taken: as
// long as one call in two or so comes in time, the late ones do not move it.

const SAID = 3, MADE = 31; // how many are kept: 0.75 s of the browser's, some 1 s of the worklet's
const TRUSTED = 5000;      // ms the browser's word is kept for (the page itself may be held up for a while)
const ANOTHER = 250;       // ms: so far away, it is another clock (a sound stopped, then taken up again): gone to at once
const FAR = 30;            // ms: a real shift (blocks lost by the output), which gliding to would take too long

const ranked = (values, share) => [...values].sort((a, b) => a - b)[Math.floor(values.length * share)];
const middle = (values) => ranked(values, 1 / 2);
const early = (values) => ranked(values, 1 / 3);

export class HeardClock {
  constructor(rate = 44100) {
    this.rate = rate;
    this.latency = 0; // seconds, from a frame made to the same heard: for the worklet's word only
    this.origin = null; // the moment the sound's frame 0 is heard at
    this.said = [];
    this.made = [];
    this.saidAt = -Infinity;
  }

  /** The browser's own word: frame 0 is heard at `origin`, as read at the moment `at`. */
  fromBrowser(origin, at) {
    if (this.said.length && Math.abs(origin - middle(this.said)) > ANOTHER) this.said = [];
    this.said = [...this.said, origin].slice(-SAID);
    this.saidAt = at;
    this.towards(middle(this.said), 0.25);
  }

  /** The worklet's: `frame` was just made, at the moment `at`. */
  fromWorklet(frame, at) {
    const made = at - (frame / this.rate) * 1000;
    if (this.made.length && Math.abs(made - early(this.made)) > ANOTHER) this.made = [];
    this.made = [...this.made, made].slice(-MADE);
    if (at - this.saidAt > TRUSTED) this.towards(early(this.made) + this.latency * 1000, 0.05);
  }

  towards(origin, share) {
    if (this.origin === null || Math.abs(origin - this.origin) > FAR) this.origin = origin;
    else this.origin += share * (origin - this.origin);
  }

  /** The frame heard at the moment `at`; null while nothing is known. */
  frameAt(at) {
    return this.origin === null ? null : Math.max(0, ((at - this.origin) / 1000) * this.rate);
  }
}
