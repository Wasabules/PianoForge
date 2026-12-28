// SPDX-License-Identifier: AGPL-3.0-or-later

// The piano in 3D is drawn here, away from the page and from the sound: its shaders may take seconds to compile, a picture
// some milliseconds, and neither holds anything else up. The page gives its canvas once, then says what is chosen; the notes
// and where the music is come straight from the audio worklet, by a port of their own; the hands of a piece, a second or
// three of reckoning, are another worker's (stage-planner.js).
//
// A picture shows what is heard as it is seen: stage-clock.js says which frame of the sound that is.
import create from './stage-module.js';
import { HeardClock } from './stage-clock.js';

/**
 * What is given up in turn when the card does not follow: first the hands of flesh are made of a quarter of their triangles, which
 * hardly shows (their light is reckoned for each point of them), then the picture is less fine (a side of it against the canvas's).
 */
const STEPS = [{ fine: 1, light: false }, { fine: 1, light: true }, { fine: 0.8, light: true }, { fine: 0.65, light: true }, { fine: 0.5, light: true }];
const TOO_SLOW = 24; // ms from a picture to the next, on the average of a second

let module, gl, canvas, timer, planner;
let asked = null;         // the last notes whose hands were wanted
let clock = new HeardClock();
let size = { width: 0, height: 0 }, step = 0, slow = 0, settled = false;
let best = { each: Infinity, step: 0, vain: 0 }; // the step that last made it better, how long a picture took there, how many since
const chosen = {};        // the look, as the page set it
let heard = null;
let running = false, last = 0, begun = 0, state = '';
const timings = [];       // the card's queries under way
let seen = { pictures: 0, cpu: 0, card: 0, cards: 0, longest: 0, late: 0, since: 0 };

const text = (pointer) => module.UTF8ToString(pointer);
const error = () => text(module._pfs_error());
const pause = (ms) => new Promise((ok) => setTimeout(ok, ms));

function set(name, value) {
  const pointer = module.stringToNewUTF8(name);
  module._pfs_set(pointer, value);
  module._free(pointer);
}

/** Copies bytes into the module's memory, runs `use(pointer, length)`, frees them. */
function withBytes(bytes, use) {
  const pointer = module._malloc(Math.max(1, bytes.length));
  module.HEAPU8.set(bytes, pointer);
  const result = use(pointer, bytes.length);
  module._free(pointer);
  return result;
}

/** From the audio worklet: { frame, at, song, speed, playing, events: [frame, status, data1, data2, ...] }. */
function fromSound(data) {
  clock.fromWorklet(data.frame, data.at);
  if (data.events?.length)
    withBytes(new Uint8Array(Float64Array.from(data.events).buffer), (pointer) => module._pfs_events(pointer, data.events.length / 4));
  if (data.song !== undefined) module._pfs_transport(data.frame, data.song, data.speed, data.playing ? 1 : 0);
}

/** The notes whose hands are wanted, if any, to who reckons them. */
function askForHands() {
  const length = module._pfs_asked_size();
  if (length === 0) return;
  const from = module._pfs_asked();
  const notes = module.HEAPU8.slice(from, from + length);
  module._pfs_asked_taken();
  asked = notes;
  planner.postMessage(notes);
}

/** A side of the picture, even, as fine as the card can follow. */
const side = (whole) => Math.max(16, 2 * Math.round((whole * STEPS[step].fine) / 2));

function draw(now) {
  if (!running) return;
  requestAnimationFrame(draw);
  const width = side(size.width), height = side(size.height);
  if (canvas.width !== width || canvas.height !== height) {
    canvas.width = width;
    canvas.height = height;
  }
  const since = last ? (now - last) / 1000 : 1 / 60;
  last = now;
  const began = performance.now();
  const at = performance.timeOrigin + now;
  const frame = clock.frameAt(at) ?? ((at - begun) / 1000) * clock.rate;
  heard = { at, seconds: frame / clock.rate }; // (what is taken to be heard, and when: a test compares it with the browser's own clock)
  const query = timer && timings.length < 6 ? gl.createQuery() : null;
  if (query) gl.beginQuery(timer.TIME_ELAPSED_EXT, query);
  const said = module._pfs_draw(frame, Math.min(since, 0.25), (at / 1000) % 3600, width, height);
  if (query) {
    gl.endQuery(timer.TIME_ELAPSED_EXT);
    timings.push(query);
  }
  while (timings.length && gl.getQueryParameter(timings[0], gl.QUERY_RESULT_AVAILABLE)) {
    const done = timings.shift();
    if (!gl.getParameter(timer.GPU_DISJOINT_EXT)) {
      seen.card += gl.getQueryParameter(done, gl.QUERY_RESULT) / 1e6;
      seen.cards++;
    }
    gl.deleteQuery(done);
  }
  askForHands();
  seen.pictures++;
  seen.cpu += performance.now() - began;
  seen.longest = Math.max(seen.longest, since * 1000);
  if (since > 0.025) seen.late++;
  const what = said < 0 ? 'wrong' : said > 0 ? 'preparing' : 'shown';
  if (what !== state) {
    state = what;
    slow = 0;
    postMessage({ type: 'state', state, message: what === 'wrong' ? error() : '' });
    if (what === 'wrong') running = false;
  }
  if (now - seen.since > 1000) {
    if (seen.since) pace(now - seen.since);
    seen = { pictures: 0, cpu: 0, card: 0, cards: 0, longest: 0, late: 0, since: now };
  }
}

function take(next) {
  step = next;
  set('lighterHands', STEPS[step].light ? 1 : 0);
}

/** From the finest again. */
function afresh() {
  slow = 0;
  settled = false;
  best = { each: Infinity, step: 0, vain: 0 };
  take(0);
}

/** Once a second: how it goes, and something given up when the card does not follow for two of them, as long as that helps. */
function pace(ms) {
  const each = ms / seen.pictures;
  if (state === 'shown' && seen.longest < 400 && !settled) { // (a longer stop is not the drawing's: a page left, a shader)
    slow = each > TOO_SLOW ? slow + 1 : 0;
    if (slow >= 2) {
      slow = 0;
      if (each < 0.93 * best.each) best = { each, step, vain: 0 };
      else best.vain++;
      if (best.vain >= 2 || step + 1 === STEPS.length) { // no better for the last two, or no more to give up: as it was at its
        settled = true;                                  // best, for good (a browser may show thirty a second whatever is drawn)
        take(best.step);
      } else take(step === 0 && !(chosen.hands > 0 && chosen.flesh > 0.5) ? 2 : step + 1);
    }
  }
  postMessage({ type: 'pace', perSecond: 1000 / each, cpu: seen.cpu / seen.pictures, card: seen.cards ? seen.card / seen.cards : null,
    longest: seen.longest, late: seen.late, width: canvas.width, height: canvas.height, light: STEPS[step].light, heard });
}

/** Who reckons the hands. When its files do not arrive (the network was cut), it is tried again, and asked again. */
function startPlanner(tries) {
  planner = new Worker(new URL('stage-planner.js', import.meta.url), { type: 'module' });
  const again = () => {
    planner.terminate();
    if (tries > 0) setTimeout(() => {
      startPlanner(tries - 1);
      if (asked) planner.postMessage(asked);
    }, 2000);
  };
  planner.onmessage = ({ data: plan }) => plan ? withBytes(plan, (pointer, length) => module._pfs_planned(pointer, length)) : again();
  planner.onerror = again;
}

async function start(data) {
  canvas = data.canvas;
  size = { width: data.width, height: data.height };
  gl = canvas.getContext('webgl2', { alpha: false, antialias: false, depth: false, stencil: false, powerPreference: 'high-performance' });
  if (!gl) throw new Error('this browser has no WebGL 2 here');
  if (!gl.getExtension('EXT_color_buffer_float')) throw new Error('this graphics card draws no picture in high range (EXT_color_buffer_float)');
  timer = data.measure ? gl.getExtension('EXT_disjoint_timer_query_webgl2') : null;
  const named = gl.getExtension('WEBGL_debug_renderer_info');
  const before = performance.now();
  canvas.addEventListener('webglcontextlost', () => { // (the card was reset, or another program needed it all)
    running = false;
    postMessage({ type: 'state', state: 'wrong', message: 'the graphics card took its memory back', again: true });
  });
  module = await create().catch((e) => { throw Object.assign(new Error('its program did not load'), { cause: e, again: true }); });
  const loaded = performance.now();
  const context = module.GL.registerContext(gl, { majorVersion: 2, minorVersion: 0, enableExtensionsByDefault: true });
  module.GL.makeContextCurrent(context);
  if (module._pfs_ask() !== 0) throw new Error(error());
  for (const [name, value] of Object.entries(data.look ?? {})) set(name, value);
  Object.assign(chosen, data.look);
  startPlanner(3);
  while (!module._pfs_arrived()) await pause(20); // (asked for the result sooner, the browser would hold every page until it is there)
  if (module._pfs_start() !== 0) throw new Error(error());
  postMessage({ type: 'started', module: loaded - before, shaders: performance.now() - loaded, card: gl.getParameter(named ? named.UNMASKED_RENDERER_WEBGL : gl.RENDERER) });
  begun = performance.timeOrigin + performance.now();
  running = true;
  requestAnimationFrame(draw);
}

let starting = null;
onmessage = async ({ data }) => {
  if (data.type === 'start') {
    starting = start(data).then(() => true, (e) => {
      postMessage({ type: 'state', state: 'wrong', message: e.message, again: e.again === true });
      return false;
    });
    return;
  }
  if (!(await starting)) return;
  switch (data.type) {
    case 'sound': // the audio worklet's port, and its rate
      clock = Object.assign(new HeardClock(data.rate), { latency: clock.latency });
      module._pfs_rate(data.rate);
      data.port.onmessage = ({ data: d }) => fromSound(d);
      break;
    case 'latency': clock.latency = data.seconds; break;
    case 'heard': clock.fromBrowser(data.origin, performance.timeOrigin + performance.now()); break;
    case 'size':
      size = { width: data.width, height: data.height };
      afresh();
      break;
    case 'look':
      for (const [name, value] of Object.entries(data.look)) set(name, value);
      Object.assign(chosen, data.look);
      if (['mood', 'hands', 'flesh'].some((name) => name in data.look)) afresh(); // (another cost)
      break;
    case 'midi': withBytes(new Uint8Array(data.bytes ?? 0), (pointer, length) => module._pfs_midi(pointer, length)); break;
    case 'part': module._pfs_part(data.part, data.on ? 1 : 0); break;
    case 'show': // the canvas is seen, or not: nothing is drawn meanwhile
      if (data.on && !running) {
        running = true;
        last = seen.since = 0;
        requestAnimationFrame(draw);
      } else if (!data.on) running = false;
      break;
    default: break;
  }
};
