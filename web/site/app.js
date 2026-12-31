// SPDX-License-Identifier: AGPL-3.0-or-later

// PianoForge in a browser: the page (keyboard, MIDI, settings, the profile kept in this browser) and the audio
// worklet that runs the engine (worklet.js, pianoforge.wasm).
import { SLIDERS, SOUND, GESTURE_ACTIONS, engineCommands, presetControls, describeGesture, gestureKeys, noteName } from './sound.js';
import { TakeLog, WavFile, midiFile as takeMidi } from './take.js';
import { HANDS, IDLE, MOODS, Stage } from './stage.js';

const $ = (id) => document.getElementById(id);
/// The rooms, the listening positions, the temperaments and the factory presets: the engine's own, written by the build.
const instrument = await (await fetch('instrument.json', { cache: 'no-cache' })).json();

// ---- Settings kept in this browser (per viewer, best effort) ----
const store = {
  get(key, fallback) {
    try {
      const v = localStorage.getItem('pianoforge.' + key);
      return v === null ? fallback : JSON.parse(v);
    } catch { return fallback; }
  },
  set(key, value) {
    try { localStorage.setItem('pianoforge.' + key, JSON.stringify(value)); } catch { /* private window */ }
  },
};

// ---- The profile, kept in IndexedDB (never uploaded) ----
const profileDb = {
  open() {
    return new Promise((resolve, reject) => {
      const request = indexedDB.open('pianoforge', 1);
      request.onupgradeneeded = () => request.result.createObjectStore('files');
      request.onsuccess = () => resolve(request.result);
      request.onerror = () => reject(request.error);
    });
  },
  async run(mode, action) {
    const db = await this.open();
    return new Promise((resolve, reject) => {
      const tx = db.transaction('files', mode);
      const request = action(tx.objectStore('files'));
      tx.oncomplete = () => resolve(request?.result);
      tx.onerror = () => reject(tx.error);
    });
  },
  // (the reverb's impulse response is kept there too, under its own key)
  get(key = 'modal-profile') { return this.run('readonly', (s) => s.get(key)).catch(() => undefined); },
  put(entry, key = 'modal-profile') { return this.run('readwrite', (s) => s.put(entry, key)); },
  remove(key = 'modal-profile') { return this.run('readwrite', (s) => s.delete(key)); },
};

// ---- State ----
const ROOM_PRESETS = instrument.rooms; // size (60 to 40 000 m3), decay s, brightness, width
const ROOM_POSITIONS = instrument.positions // metres from the piano (1 m: the engine's sound, heard from the keyboard)
  .map((p) => ({ name: `${p.name} (${p.distance} m)`, distance: p.distance }));
const ROOM_MODEL = 2; // the stored settings' model: 2, the listening position (1: a level against the dry sound)
const OPTIONS = [ // pf_set_option
  ['Soundboard body', true], ['Attack residual', true], ['Sympathetic resonance', true],
  ['Held keys resonate', true], ['Pedal catches releases', true], ['Release noise', true],
];
const COMPUTER_KEYS = ['KeyA', 'KeyW', 'KeyS', 'KeyE', 'KeyD', 'KeyF', 'KeyT', 'KeyG', 'KeyY', 'KeyH', 'KeyU', 'KeyJ',
  'KeyK', 'KeyO', 'KeyL', 'KeyP', 'Semicolon']; // physical places: QWERTY names, AZERTY keys alike

let context = null, node = null, profile = null, midi = null;
let stage = null;              // the piano in 3D, while it is shown
let midiFile = null;           // { name, bytes, notes, tracks, length, parts } once the worklet has read it
let transposition = 0;
let filePosition = 0, filePlaying = false, seeking = false;
let fileKeys = new Set();      // the keys the MIDI file has sounding (from the worklet)
let octave = store.get('octave', 4), velocity = store.get('velocity', 100);
const held = new Map();        // computer key code -> note
const pointers = new Map();    // pointer id -> note
const sounding = new Uint8Array(128); // notes down, any source (for the keyboard's display)
const keys = new Map();        // note -> element

function message(text, kind = '') {
  $('message').textContent = text;
  $('message').className = 'message ' + kind;
}

// ---- What the page is doing: the header's line, a bar filling as a download goes, moving while the size is unknown ----
const tasks = new Map(); // name -> { text, fraction }: the last one started is shown

function task(name, text, fraction = null) {
  tasks.delete(name);
  tasks.set(name, { text, fraction });
  showTasks();
}

function taskDone(name) {
  tasks.delete(name);
  showTasks();
}

function showTasks() {
  showTaskViews();
  if (typeof showSteps === 'function' && document.getElementById('steps')) showSteps();
  const shown = [...tasks.values()].pop();
  $('busy').hidden = !shown;
  if (!shown) return;
  $('busyText').textContent = shown.text + (tasks.size > 1 ? ` (and ${tasks.size - 1} more)` : '');
  $('busyText').title = [...tasks.values()].map((t) => t.text).join('\n');
  const bar = $('busyBar');
  if (shown.fraction === null) bar.removeAttribute('value'); // indeterminate: it moves
  else bar.value = Math.min(1, Math.max(0, shown.fraction));
}

/// The same tasks where they concern what is in sight: a piano's download, in its card.
function showTaskViews() {
  const view = document.getElementById('pianoProgress');
  if (!view) return;
  const running = tasks.get('download') || tasks.get('save');
  view.hidden = !running;
  if (!running) return;
  view.querySelector('span').textContent = running.text;
  const bar = view.querySelector('progress');
  if (running.fraction === null) bar.removeAttribute('value');
  else bar.value = running.fraction;
}

const MB = (bytes) => (bytes / 1e6).toFixed(0);

function send(command, transfer) {
  stage?.follow(command);
  if (node) node.port.postMessage(command, transfer ?? []);
}

// ---- The keyboard ----
function buildKeyboard() {
  const board = $('keyboard');
  const whites = [];
  for (let note = 21; note <= 108; note++) {
    const black = [1, 3, 6, 8, 10].includes(note % 12);
    const key = document.createElement('div');
    key.className = black ? 'black' : 'white';
    key.dataset.note = note;
    if (!black) {
      if (note % 12 === 0) key.innerHTML = `<span class="label">C${note / 12 - 1}</span>`;
      board.appendChild(key);
      whites.push(key);
    } else {
      board.appendChild(key); // positioned after layout
    }
    keys.set(note, key);
  }
  const place = () => {
    const width = board.clientWidth / whites.length;
    let white = 0;
    for (let note = 21; note <= 108; note++) {
      const key = keys.get(note);
      if (key.className.startsWith('white')) { white++; continue; }
      key.style.width = `${width * 0.6}px`;
      key.style.left = `${white * width - width * 0.3}px`;
    }
  };
  new ResizeObserver(place).observe(board);
  place();

  const noteAt = (event) => {
    const element = document.elementFromPoint(event.clientX, event.clientY);
    return element?.dataset?.note ? { note: Number(element.dataset.note), element } : null;
  };
  const strike = (pointerId, hit, event) => {
    const rect = hit.element.getBoundingClientRect();
    const v = Math.max(1, Math.min(127, Math.round(1 + 126 * (event.clientY - rect.top) / rect.height)));
    noteOn(hit.note, v, false);
    pointers.set(pointerId, hit.note);
  };
  board.addEventListener('pointerdown', (event) => {
    const hit = noteAt(event);
    if (!hit) return;
    board.setPointerCapture(event.pointerId);
    strike(event.pointerId, hit, event);
  });
  board.addEventListener('pointermove', (event) => { // a glissando
    if (!pointers.has(event.pointerId)) return;
    const hit = noteAt(event);
    if (hit && hit.note !== pointers.get(event.pointerId)) {
      noteOff(pointers.get(event.pointerId));
      strike(event.pointerId, hit, event);
    }
  });
  const release = (event) => {
    if (!pointers.has(event.pointerId)) return;
    noteOff(pointers.get(event.pointerId));
    pointers.delete(event.pointerId);
  };
  board.addEventListener('pointerup', release);
  board.addEventListener('pointercancel', release);
}

function show(note, down) {
  if (note < 0 || note > 127) return;
  sounding[note] = Math.max(0, sounding[note] + (down ? 1 : -1));
  keys.get(note)?.classList.toggle('down', sounding[note] > 0 || fileKeys.has(note));
}

/** The MIDI file's sounding keys, from the worklet: the display follows. */
function showFileKeys(list) {
  const now = new Set(list);
  for (const note of new Set([...fileKeys, ...now]))
    keys.get(note)?.classList.toggle('down', sounding[note] > 0 || now.has(note));
  fileKeys = now;
}

function noteOn(note, v, curved) {
  send({ type: 'midi', status: 0x90, data1: note, data2: v, curved });
  show(note, true);
}

function noteOff(note) {
  send({ type: 'midi', status: 0x80, data1: note, data2: 64, curved: false });
  show(note, false);
}

function pedal(controller, down) {
  send({ type: 'midi', status: 0xb0, data1: controller, data2: down ? 127 : 0, curved: false });
}

// ---- The computer keyboard ----
function typing(event) {
  return event.target instanceof HTMLInputElement && event.target.type !== 'range' && event.target.type !== 'checkbox';
}

window.addEventListener('keydown', (event) => {
  if (document.querySelector('dialog[open]')) return; // a dialog keeps its keys (a search, Esc); releases still pass
  if (event.ctrlKey && !event.altKey && !typing(event)) { // the MIDI file player
    if (event.code === 'Space') { event.preventDefault(); togglePlay(); }
    else if (event.code === 'Home') { event.preventDefault(); stopFile(); }
    else if (event.code === 'KeyS') { event.preventDefault(); saveTake(); }
    else if (event.code === 'ArrowLeft' || event.code === 'ArrowRight') { event.preventDefault(); nudge(event.code === 'ArrowLeft' ? -5 : 5); }
    return;
  }
  if (typing(event) || event.ctrlKey || event.metaKey || event.altKey) return;
  if (event.code === 'Space') { event.preventDefault(); if (!event.repeat) pedal(64, true); return; }
  if (event.repeat) return;
  const index = COMPUTER_KEYS.indexOf(event.code);
  if (index >= 0) {
    const note = 12 * (octave + 1) + index;
    if (!held.has(event.code) && note >= 21 && note <= 108) {
      held.set(event.code, note);
      noteOn(note, velocity, false);
    }
  } else if (event.code === 'KeyZ' || event.code === 'KeyX') {
    octave = Math.max(0, Math.min(7, octave + (event.code === 'KeyX' ? 1 : -1)));
    $('octave').textContent = octave;
    store.set('octave', octave);
  } else if (event.code === 'KeyC' || event.code === 'KeyV') {
    velocity = Math.max(1, Math.min(127, velocity + (event.code === 'KeyV' ? 10 : -10)));
    $('velocityOut').textContent = velocity;
    store.set('velocity', velocity);
  } else if (event.code === 'KeyB') {
    pedal(66, true);
  } else if (event.code === 'KeyN') {
    pedal(67, true);
  } else if (event.code === 'KeyR') {
    toggleRecording();
  }
});

window.addEventListener('keyup', (event) => {
  if (event.code === 'Space' && !event.ctrlKey) { pedal(64, false); return; }
  if (event.code === 'KeyB') { pedal(66, false); return; }
  if (event.code === 'KeyN') { pedal(67, false); return; }
  const note = held.get(event.code);
  if (note !== undefined) {
    held.delete(event.code);
    noteOff(note);
  }
});

window.addEventListener('blur', () => { // keys released while the page was not looking
  for (const note of held.values()) noteOff(note);
  held.clear();
});

// ---- MIDI keyboards (Web MIDI) ----
// The MIDI keyboards, asked for only when the visitor clicks "Connect a MIDI keyboard": the browser asks first, and
// Firefox's question is a dialog over the page (installing a permission add-on for the site) that waits for an
// answer; asked at Start, it held the page still. Once allowed, the keyboards connect by themselves at Start.
async function midiPermission() {
  try { return (await navigator.permissions.query({ name: 'midi' })).state; } catch { return 'unknown'; }
}

async function connectMidiIfAllowed() {
  if (!navigator.requestMIDIAccess) {
    $('midiLine').textContent = 'MIDI: this browser has no Web MIDI (Chrome, Edge and Firefox do)';
    $('midiConnect').hidden = true;
    return;
  }
  if (!midi && (await midiPermission()) === 'granted') connectMidi();
}

async function connectMidi() {
  if (!navigator.requestMIDIAccess) return connectMidiIfAllowed();
  // (the button stays: a question closed without an answer may leave the browser's promise waiting for good)
  task('midi', /firefox/i.test(navigator.userAgent)
    ? 'Waiting for Firefox: allow MIDI for this site (it installs a small permission add-on)...'
    : 'Waiting for the browser: allow MIDI for this site...');
  try {
    midi = await navigator.requestMIDIAccess({ sysex: false });
  } catch (error) {
    $('midiLine').textContent = 'MIDI: not allowed (' + error.message + ')';
    return;
  } finally {
    taskDone('midi');
  }
  $('midiConnect').hidden = true;
  const attach = () => {
    const names = [];
    for (const input of midi.inputs.values()) {
      input.onmidimessage = ({ data, timeStamp }) => {
        const [status, data1 = 0, data2 = 0] = data;
        const type = status & 0xf0;
        if (type !== 0x80 && type !== 0x90 && type !== 0xb0) return;
        if (type === 0xb0 && data1 === 64) { // the sustain pedal, through its curve
          send({ type: 'midi', status, data1, data2: pedalCurve(data2), curved: false });
          return;
        }
        send({ type: 'midi', status, data1, data2, curved: true, seconds: (timeStamp || performance.now()) / 1000 }); // (when: the gestures)
        if (type === 0x90 && data2 > 0) show(data1, true);
        else if (type === 0x80 || type === 0x90) show(data1, false);
      };
      names.push(input.name);
    }
    $('midiLine').textContent = names.length ? 'MIDI: ' + names.join(', ') : 'MIDI: no keyboard connected';
  };
  midi.onstatechange = attach;
  attach();
  showGestures(); // (they can be learned now)
}

// ---- The MIDI file player (it plays in the worklet, to the sample: the lab's sequence player) ----
const clock = (seconds) => {
  const s = Math.max(0, Math.floor(seconds));
  return `${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}`;
};

/** The time at the speed set: one second per second, against the duration at that speed; away from 100 %, the
 *  file's own time in brackets. */
function timeText(position, length, speed) {
  if (Math.abs(speed - 1) < 1e-3) return `${clock(position)} / ${clock(length)}`;
  return `${clock(position / speed)} / ${clock(length / speed)}   (file ${clock(position)} / ${clock(length)})`;
}

const speedFactor = () => Number($('midiSpeed').value) / 100;

function showPlayer() {
  const loaded = !!midiFile;
  for (const id of ['midiPlay', 'midiStop', 'midiPosition']) $(id).disabled = !loaded;
  showRecorder();
  $('midiPlay').innerHTML = filePlaying ? '&#10074;&#10074;' : '&#9654;';
  $('midiPlay').classList.toggle('on', filePlaying);
  if (!loaded) {
    $('midiTime').textContent = '-:-- / -:--';
    return;
  }
  $('midiPosition').max = String(Math.max(0.01, midiFile.length));
  if (!seeking) $('midiPosition').value = String(filePosition);
  const at = seeking ? Number($('midiPosition').value) : filePosition;
  $('midiTime').textContent = timeText(at, midiFile.length, speedFactor());
}

function openMidiBytes(name, bytes, credit = '') {
  midiFile = { name, bytes };
  $('midiCredit').textContent = credit; // a library piece's (its licence asks for it where it plays)
  if (node) send({ type: 'midiFile', bytes: bytes.slice(0) });
  else message(`${midiFile.name}: it goes to the engine once started (Start).`);
}

function openMidi(file) {
  if (!file) return;
  file.arrayBuffer().then((bytes) => openMidiBytes(file.name.replace(/\.(mid|midi|smf|kar)$/i, ''), bytes));
}

// ---- The MIDI gallery: media/midi (library.json and its files), copied next to the page by its build ----
let library = null;
let galleryChoice = 0;
let pendingPlay = false; // a piece asked to play before the engine had it

async function loadLibrary() {
  try {
    const response = await fetch('midi/library.json', { cache: 'no-cache' });
    if (!response.ok) return;
    library = await response.json();
  } catch { /* a page served without it: only one's own files */ }
  for (const id of ['openGallery', 'stepGallery']) $(id).hidden = !library?.pieces?.length;
}

const fold = (text) => text.normalize('NFD').replace(/[̀-ͯ]/g, '').toLowerCase(); // "Frederic" finds Frédéric

function openGallery() {
  if (!library?.pieces?.length) return;
  if (midiFile?.piece !== undefined) galleryChoice = midiFile.piece;
  renderGallery();
  $('gallery').showModal();
  $('gallerySearch').focus();
}

function shownPieces() {
  const query = fold($('gallerySearch').value.trim());
  return library.pieces.map((piece, index) => ({ piece, index }))
    .filter(({ piece }) => !query || fold(`${piece.composer} ${piece.title}`).includes(query));
}

function renderGallery() {
  const shown = shownPieces();
  if (shown.length && !shown.some(({ index }) => index === galleryChoice)) galleryChoice = shown[0].index;
  const items = [];
  let composer = null;
  for (const { piece, index } of shown) {
    if (piece.composer !== composer) {
      composer = piece.composer;
      items.push(el('li', { className: 'group', role: 'presentation' }, composer, library.composers?.[composer] && el('small', { textContent: library.composers[composer] })));
    }
    const playing = midiFile?.piece === index;
    const item = el('li', { className: 'item', role: 'option' },
      el('span', { className: 'title', textContent: piece.title }),
      el('span', { className: 'meta' }, el('span', { textContent: clock(piece.seconds) }),
        el('span', { className: 'badge', textContent: playing ? (filePlaying ? 'playing' : 'opened') : '' })));
    item.setAttribute('aria-selected', String(index === galleryChoice));
    item.addEventListener('click', () => { galleryChoice = index; renderGallery(); });
    item.addEventListener('dblclick', () => openPiece(index, true));
    items.push(item);
  }
  if (!shown.length) items.push(el('li', { className: 'empty', textContent: 'No piece matches.' }));
  $('galleryList').replaceChildren(...items);
  $('galleryList').querySelector('[aria-selected="true"]')?.scrollIntoView({ block: 'nearest' });
  renderPiece(shown.length ? library.pieces[galleryChoice] : null);
  const credits = Object.values(library.collections ?? {});
  $('galleryFoot').replaceChildren(...credits.flatMap((c) => [
    `${library.pieces.length} pieces. MIDI files by ${c.author} (`, link(c.url, c.url.replace(/^https?:\/\/(www\.)?/, '')),
    '), under ', link(c.license_url, c.license_name || c.license), '. Enter plays the piece chosen, the arrows move.']));
}

function renderPiece(piece) {
  if (!piece) { $('galleryDetail').replaceChildren(el('p', { className: 'dim', textContent: 'Choose a piece on the left.' })); return; }
  const index = library.pieces.indexOf(piece);
  const collection = library.collections?.[piece.collection] ?? {};
  const years = library.composers?.[piece.composer];
  const play = el('button', { className: 'primary', textContent: '▶  Play' });
  play.addEventListener('click', () => openPiece(index, true));
  const open = el('button', { textContent: 'Open without playing' });
  open.addEventListener('click', () => openPiece(index, false));
  const before = !profile ? 'Play asks for a piano first: the engine needs one.' : !node ? 'Play starts the engine first.' : '';
  $('galleryDetail').replaceChildren(
    el('p', { className: 'eyebrow', textContent: years ? `${piece.composer}, ${years}` : piece.composer }),
    el('h3', { textContent: piece.title }),
    el('p', { className: 'by', textContent: `Played by ${collection.author ?? 'its author'}: a performance recorded as MIDI, with its touch and its pedal.` }),
    el('div', { className: 'actions' }, play, open),
    before && el('p', { className: 'dim before', textContent: before }),
    el('dl', { className: 'facts' },
      fact('Duration', clock(piece.seconds)),
      piece.notes && fact('Notes', piece.notes.toLocaleString('en')),
      piece.pedal !== undefined && fact('Pedal down', piece.pedal > 0 ? `${Math.round(piece.pedal * 100)} %` : 'never (dry)'),
      piece.low !== undefined && fact('Range', `${noteName(piece.low)} to ${noteName(piece.high)}`)),
    el('div', { className: 'credit' },
      el('p', {}, 'MIDI file by ', el('strong', { textContent: collection.author ?? '' }), ', source: ', link(collection.url, collection.url ?? '')),
      el('p', {}, 'Licence: ', link(collection.license_url, collection.license_name || collection.license),
        ` (${collection.license}). The file is his, unchanged: `, el('code', { textContent: piece.file })),
      el('p', { className: 'dim', textContent: `Credit as the licence asks: ${collection.credit}` })));
}

/// Opens a piece of the gallery in the player; with `play`, plays it, starting the engine first when needed.
async function openPiece(index, play) {
  const piece = library.pieces[index];
  if (play && !node) {
    if (!profile) {
      $('gallery').close();
      message(`${piece.title}: choose a piano first, then Play again.`, 'bad');
      openPianos();
      return;
    }
    if (!context) $('start').click(); // within the click: the browser lets the audio start
  }
  $('gallery').close();
  pendingPlay = play;
  try {
    const response = await fetch('midi/' + piece.file);
    if (!response.ok) throw new Error(`HTTP ${response.status}`);
    const collection = library.collections?.[piece.collection];
    openMidiBytes(`${piece.composer}: ${piece.title}`, await response.arrayBuffer(),
                  collection ? `MIDI: ${collection.credit} (${collection.license})` : '');
    midiFile.piece = index;
  } catch (error) {
    pendingPlay = false;
    message(`Cannot open ${piece.title}: ${error.message}`, 'bad');
  }
}

$('gallerySearch').addEventListener('input', renderGallery);
$('midiConnect').addEventListener('click', () => connectMidi());
for (const id of ['pianoChip', 'stepChoose', 'changePiano']) $(id).addEventListener('click', openPianos);
for (const id of ['openGallery', 'stepGallery']) $(id).addEventListener('click', openGallery);
$('stepStart').addEventListener('click', () => { if (!context) $('start').click(); });
$('gallery').addEventListener('keydown', (event) => {
  const shown = shownPieces().map(({ index }) => index);
  const at = shown.indexOf(galleryChoice);
  if (event.key === 'ArrowDown' || event.key === 'ArrowUp') {
    event.preventDefault();
    galleryChoice = shown[Math.max(0, Math.min(shown.length - 1, at + (event.key === 'ArrowDown' ? 1 : -1)))] ?? galleryChoice;
    renderGallery();
  } else if (event.key === 'Enter' && shown.length) {
    event.preventDefault();
    openPiece(galleryChoice, true);
  }
});

function showParts() {
  const parts = midiFile?.parts ?? [];
  const list = $('partsList');
  list.textContent = '';
  parts.forEach((part, i) => {
    const label = document.createElement('label');
    const box = document.createElement('input');
    box.type = 'checkbox';
    box.checked = part.enabled;
    box.addEventListener('change', () => {
      part.enabled = box.checked;
      send({ type: 'midiPart', part: i, on: box.checked });
      showParts();
    });
    const name = part.name || `Track ${part.track + 1}`;
    label.append(box, ` ${i + 1}. ${name}   (channel ${part.channel + 1}${part.instrument ? ', ' + part.instrument : ''}, ${part.notes} notes)`);
    list.appendChild(label);
  });
  const playing = parts.filter((p) => p.enabled).length;
  $('midiPartsSummary').textContent = parts.length > 1 ? `Tracks ${playing}/${parts.length}` : 'Tracks';
  $('midiParts').style.visibility = midiFile ? 'visible' : 'hidden';
}

function setAllParts(on) {
  (midiFile?.parts ?? []).forEach((part, i) => {
    part.enabled = on;
    send({ type: 'midiPart', part: i, on });
  });
  showParts();
}

function transposeBy(semitones) {
  if (!midiFile) return;
  transposition = Math.max(-48, Math.min(48, transposition + semitones));
  send({ type: 'midiTranspose', semitones: transposition });
  showTranspose();
}

function showTranspose() {
  const t = transposition, n = Math.abs(t), sign = t > 0 ? '+' : '-';
  $('transposeOut').textContent = t === 0 ? '0' : `${sign}${n} st` + (n % 12 === 0 ? ` (${sign}${n / 12} oct)` : '');
  $('transposeOut').classList.toggle('on', t !== 0);
}

function togglePlay() {
  if (!midiFile) return;
  send({ type: filePlaying ? 'midiPause' : 'midiPlay' });
  filePlaying = !filePlaying;
  showPlayer();
}

function stopFile() {
  if (!midiFile) return;
  send({ type: 'midiStop' });
  filePlaying = false;
  filePosition = 0;
  showPlayer();
}

function nudge(seconds) {
  if (!midiFile) return;
  send({ type: 'midiSeek', seconds: Math.max(0, Math.min(midiFile.length, filePosition + seconds)) });
}

function buildPlayer() {
  $('midiFile').addEventListener('change', (event) => openMidi(event.target.files?.[0]));
  $('midiPlay').addEventListener('click', togglePlay);
  $('partsAll').addEventListener('click', () => setAllParts(true));
  $('partsNone').addEventListener('click', () => setAllParts(false));
  $('octDown').addEventListener('click', () => transposeBy(-12));
  $('semiDown').addEventListener('click', () => transposeBy(-1));
  $('semiUp').addEventListener('click', () => transposeBy(1));
  $('octUp').addEventListener('click', () => transposeBy(12));
  document.addEventListener('click', (event) => { // the parts menu closes on a click elsewhere
    if (!$('midiParts').contains(event.target)) $('midiParts').open = false;
  });
  showTranspose();
  $('midiStop').addEventListener('click', stopFile);
  $('midiPosition').addEventListener('input', () => { seeking = true; showPlayer(); });
  $('midiPosition').addEventListener('change', () => {
    seeking = false;
    filePosition = Number($('midiPosition').value);
    send({ type: 'midiSeek', seconds: filePosition });
    showPlayer();
  });
  $('midiSpeed').value = String(store.get('midiSpeed', 100));
  $('midiLoop').checked = store.get('midiLoop', false);
  const speedChanged = () => {
    $('midiSpeedOut').textContent = `${$('midiSpeed').value} %`;
    store.set('midiSpeed', Number($('midiSpeed').value));
    send({ type: 'midiSpeed', factor: speedFactor() });
    showPlayer();
  };
  $('midiSpeed').addEventListener('input', speedChanged);
  $('midiSpeed').addEventListener('dblclick', () => { $('midiSpeed').value = '100'; speedChanged(); });
  $('midiLoop').addEventListener('change', () => {
    store.set('midiLoop', $('midiLoop').checked);
    send({ type: 'midiLoop', on: $('midiLoop').checked });
  });
  $('midiSpeedOut').textContent = `${$('midiSpeed').value} %`;
  // A MIDI file dropped anywhere on the page.
  const midiIn = (event) => [...(event.dataTransfer?.items ?? [])].some((i) => i.kind === 'file');
  window.addEventListener('dragover', (event) => { if (midiIn(event)) { event.preventDefault(); document.body.classList.add('dropping'); } });
  window.addEventListener('dragleave', () => document.body.classList.remove('dropping'));
  window.addEventListener('drop', (event) => {
    event.preventDefault();
    document.body.classList.remove('dropping');
    const file = [...(event.dataTransfer?.files ?? [])].find((f) => /\.(mid|midi|smf|kar)$/i.test(f.name));
    if (file) openMidi(file);
  });
  showPlayer();
  showParts();
}

// ---- Settings ----
// The rooms of one's own: a built-in room's character, its level, a distance and keep loudness, named.
let userRooms = store.get('userRooms', []);
const roomChoice = () => { // the room list's selection: a built-in preset, or one of one's own
  const v = $('roomPreset').value;
  return v.startsWith('u') ? userRooms[Number(v.slice(1))] : ROOM_PRESETS[Number(v)];
};
function fillRooms(selected) {
  const list = $('roomPreset');
  list.innerHTML = '';
  ROOM_PRESETS.forEach((p, i) => list.add(new Option(p.name, String(i))));
  if (userRooms.length) {
    const group = document.createElement('optgroup');
    group.label = 'My presets';
    userRooms.forEach((p, i) => group.appendChild(new Option(p.name, 'u' + i)));
    list.appendChild(group);
  }
  list.value = selected;
  if (list.selectedIndex < 0) list.value = '2';
  $('roomDelete').disabled = !list.value.startsWith('u');
}

// The sustain pedal's curve: the travel it really covers, then a power law (the lab draws five points).
let pedalLearning = null;
function pedalCurve(value) {
  const lo = Number($('pedalMin').value) || 0, hi = Math.max(lo + 1, Number($('pedalMax').value) || 127);
  if (pedalLearning) {
    pedalLearning.min = Math.min(pedalLearning.min, value);
    pedalLearning.max = Math.max(pedalLearning.max, value);
  }
  const out = value <= lo ? 0 : value >= hi ? 127 : Math.round(127 * Math.pow((value - lo) / (hi - lo), Number($('pedalShape').value) || 1));
  $('pedalReadout').textContent = `Pedal: sends ${value} -> the engine receives ${out}`
    + (pedalLearning ? `   (learning: lowest ${pedalLearning.min}, highest ${pedalLearning.max})` : '');
  return out;
}

function settings() {
  const preset = roomChoice() ?? ROOM_PRESETS[2];
  return {
    volume: Number($('volume').value),
    room: { size: preset.size, decay: preset.decay, brightness: preset.brightness, width: preset.width, on: $('roomOn').checked,
            levelDb: Number($('roomLevel').value), distance: Number($('roomDistance').value), keepLoudness: $('roomKeep').checked,
            headphones: $('roomHeard').value === 'headphones' },
    pedal: { min: Number($('pedalMin').value), max: Number($('pedalMax').value), shape: $('pedalShape').value },
    options: OPTIONS.map((_, i) => $('option' + i).checked),
    sympathetic: Number($('sympathetic').value),
    unison: Number($('unison').value),
    absorption: Number($('absorption').value),
    a4: Number($('a4').value) || 440,
    temperament: Number($('temperament').value),
    temperamentRoot: Number($('temperamentRoot').value),
    controls: Object.fromEntries(SLIDERS.map((c) => [c.id, Number($(c.id).value)])),
    reverbOn: $('reverbOn').checked,
    curveMax: Math.max(20, Math.min(127, Number($('curveMax').value) || 127)),
  };
}

function apply() {
  const s = settings();
  $('volumeOut').textContent = `${s.volume.toFixed(1)} dB`;
  $('roomLevelOut').textContent = `${s.room.levelDb} dB`;
  $('roomDistanceOut').textContent = `${s.room.distance.toFixed(1)} m`;
  $('sympatheticOut').textContent = `${s.sympathetic} dB`;
  $('unisonOut').textContent = `${s.unison} %`;
  $('absorptionOut').textContent = `${s.absorption} %`;
  store.set('settings', { ...s, roomPreset: $('roomPreset').value, roomPosition: $('roomPosition').value, roomModel: ROOM_MODEL });
  for (const c of SLIDERS) $(c.id + 'Out').textContent = c.show($(c.id).value);
  $('temperamentRoot').disabled = s.temperament === 0;
  for (const command of engineCommands(s)) send(command);
  showPreset();
}

// ---- The sound presets: the factory's (instrument.json) and one's own ----
// A factory preset sets the sound and leaves the tuning, the volume and the keyboard alone; one's own keeps the tuning too.
let userPresets = store.get('userPresets', []);
const TUNING = ['a4', 'temperament', 'temperamentRoot'];
const control = (id) => ($(id).type === 'checkbox' ? $(id).checked : $(id).type === 'range' ? Number($(id).value) : $(id).value);

/// The preset chosen, as the values of the page's controls.
function presetValues(choice) {
  if (choice?.startsWith('u')) {
    const own = userPresets.find((p) => p.name === choice.slice(1));
    if (!own) return null;
    const values = { ...own.values };
    // Its room by name: one's own rooms come and go. One that is gone: the hall.
    const mine = userRooms.findIndex((r) => r.name === values.roomPreset), builtIn = ROOM_PRESETS.findIndex((r) => r.name === values.roomPreset);
    values.roomPreset = mine >= 0 ? 'u' + mine : String(builtIn >= 0 ? builtIn : instrument.defaults.room);
    return values;
  }
  const preset = instrument.presets[Number(choice?.slice(1))];
  return preset ? presetControls(preset) : null;
}

const presetModified = () => {
  const values = presetValues(presetChoice);
  return !values || Object.entries(values).some(([id, v]) => (typeof v === 'number' ? Math.abs(Number($(id).value) - v) > 1e-6 : control(id) !== v));
};
let presetChoice = store.get('preset', 'f0');

function fillPresets() {
  for (const list of [$('soundPreset'), $('soundPreset2')]) {
    const group = (label, options) => {
      const g = document.createElement('optgroup');
      g.label = label;
      g.append(...options);
      return g;
    };
    list.replaceChildren(group('PianoForge', instrument.presets.map((p, i) => new Option(p.name, 'f' + i))),
      ...(userPresets.length ? [group('My presets', userPresets.map((p) => new Option(p.name, 'u' + p.name)))] : []));
  }
}

function showPreset() {
  const own = presetChoice.startsWith('u'), modified = presetModified();
  for (const list of [$('soundPreset'), $('soundPreset2')]) {
    for (const option of list.options) {
      const name = option.value.startsWith('u') ? option.value.slice(1) : instrument.presets[Number(option.value.slice(1))].name;
      const text = option.value === presetChoice && modified ? `${name} (modified)` : name;
      if (option.textContent !== text) option.textContent = text;
    }
    list.value = presetChoice;
  }
  $('presetRevert').disabled = !modified;
  $('presetDelete').disabled = !own;
  $('presetNote').textContent = own ? 'One of your own: the sound, the room and the tuning.'
    : instrument.presets[Number(presetChoice.slice(1))]?.description ?? '';
}

function choosePreset(choice) {
  const values = presetValues(choice);
  if (!values) return;
  presetChoice = choice;
  store.set('preset', choice);
  for (const [id, v] of Object.entries(values)) {
    if ($(id).type === 'checkbox') $(id).checked = v; else $(id).value = String(v);
  }
  $('roomDelete').disabled = !$('roomPreset').value.startsWith('u');
  apply();
}

function buildPresets() {
  if (!presetValues(presetChoice)) presetChoice = 'f0';
  fillPresets();
  for (const list of [$('soundPreset'), $('soundPreset2')]) list.addEventListener('change', () => choosePreset(list.value));
  $('presetRevert').addEventListener('click', () => choosePreset(presetChoice));
  $('presetSave').addEventListener('click', () => {
    const name = (prompt('A name for this instrument: its sound, its room and its tuning (an existing name is replaced):',
      presetChoice.startsWith('u') ? presetChoice.slice(1) : '') ?? '').trim();
    if (!name) return;
    const values = Object.fromEntries([...SOUND.map((c) => c.id), ...TUNING].map((id) => [id, control(id)]));
    values.roomPreset = roomChoice().name;
    const i = userPresets.findIndex((p) => p.name === name);
    if (i >= 0) userPresets[i] = { name, values }; else userPresets.push({ name, values });
    store.set('userPresets', userPresets);
    fillPresets();
    presetChoice = 'u' + name;
    store.set('preset', presetChoice);
    showPreset();
  });
  $('presetDelete').addEventListener('click', () => {
    const name = presetChoice.slice(1);
    if (!presetChoice.startsWith('u') || !confirm(`Delete the preset "${name}"? The sound as it is now stays.`)) return;
    userPresets = userPresets.filter((p) => p.name !== name);
    store.set('userPresets', userPresets);
    presetChoice = 'f0';
    store.set('preset', presetChoice);
    fillPresets();
    showPreset();
  });
  // The lists of the bar give the keys back once a choice is made: the computer keyboard plays.
  for (const list of document.querySelectorAll('.bar select')) list.addEventListener('change', () => list.blur());
}

/// The sliders of a group (sound.js), as the page's other rows; a double click puts one back.
function buildSliders() {
  for (const place of document.querySelectorAll('[data-sliders]')) {
    for (const c of SLIDERS.filter((slider) => slider.group === place.dataset.sliders)) {
      const input = el('input', { id: c.id, type: 'range', min: c.min, max: c.max, step: c.step, title: 'Double click: its default' });
      input.value = String(c.value);
      input.addEventListener('input', apply);
      input.addEventListener('dblclick', () => { input.value = String(c.value); apply(); });
      const label = el('label', { textContent: c.label });
      label.htmlFor = c.id;
      place.append(el('div', { className: 'row' }, label, el('div', { className: 'control' }, input, el('output', { id: c.id + 'Out' })),
        el('p', { className: 'note', textContent: c.note ?? '' })));
    }
  }
  for (const button of document.querySelectorAll('[data-reset]'))
    button.addEventListener('click', () => {
      for (const c of SLIDERS) if (c.group === button.dataset.reset) $(c.id).value = String(c.value);
      apply();
    });
}

// ---- The convolution reverb's impulse response: a sound file, kept in this browser ----
const MAX_IMPULSE_SECONDS = 12;
let impulse = null; // { name, bytes, rate, channels }: decoded at the engine's rate

async function decodeImpulse(name, bytes, rate) {
  const sound = await new OfflineAudioContext(2, 1, rate).decodeAudioData(bytes.slice(0)); // (it converts to that rate)
  const frames = Math.min(sound.length, Math.round(MAX_IMPULSE_SECONDS * rate));
  if (!frames) throw new Error('it holds no sound');
  const channels = [0, 1].slice(0, Math.min(2, sound.numberOfChannels)).map((c) => sound.getChannelData(c).slice(0, frames));
  return { name, bytes, rate, channels };
}

function showImpulse(error = '') {
  $('impulseLine').textContent = error || (impulse
    ? `${impulse.name}: ${(impulse.channels[0].length / impulse.rate).toFixed(1)} s, ${impulse.channels.length > 1 ? 'stereo' : 'mono'}`
    : 'No impulse response yet: choose a file, the reverb needs one.');
  $('impulseClear').disabled = !impulse;
}

/// To the engine, at its rate (it is decoded again when that changed).
async function sendImpulse() {
  if (!node || !impulse) return;
  try {
    if (impulse.rate !== context.sampleRate) impulse = await decodeImpulse(impulse.name, impulse.bytes, context.sampleRate);
    send({ type: 'impulse', channels: impulse.channels });
  } catch (error) { showImpulse(`${impulse.name}: ${error.message}`); }
}

function buildReverb() {
  $('reverbOn').addEventListener('change', apply);
  $('impulseFile').addEventListener('change', async (event) => {
    const file = event.target.files?.[0];
    event.target.value = '';
    if (!file) return;
    try {
      const bytes = await file.arrayBuffer();
      impulse = await decodeImpulse(file.name, bytes, context?.sampleRate ?? 44100);
    } catch (error) {
      showImpulse(`${file.name} is not a sound this browser reads (${error.message}).`);
      return;
    }
    showImpulse();
    $('reverbOn').checked = true; // chosen to be heard
    apply();
    sendImpulse();
    profileDb.put({ name: impulse.name, bytes: impulse.bytes }, 'impulse').catch(() => {});
  });
  $('impulseClear').addEventListener('click', () => {
    impulse = null;
    send({ type: 'impulse', channels: [] });
    profileDb.remove('impulse').catch(() => {});
    $('reverbOn').checked = false;
    showImpulse();
    apply();
  });
  showImpulse();
  profileDb.get('impulse').then(async (entry) => {
    if (!entry || impulse) return;
    try { impulse = await decodeImpulse(entry.name, entry.bytes, context?.sampleRate ?? 44100); } catch { return; }
    showImpulse();
    sendImpulse();
  });
}

// ---- Piano gestures: recognised in the worklet, on the MIDI keyboard's own notes (pf::PianoGestures) ----
let gestures = GESTURE_ACTIONS.map((a) => store.get('gesture.' + a.key, a.fallback));
let learning = -1;

function sendGestures() { send({ type: 'gestures', on: $('gesturesOn').checked, list: gestures }); }

function assignGesture(action, text) {
  gestures = gestures.map((g, i) => (i === action ? text : g === text ? '' : g)); // a gesture does one thing
  GESTURE_ACTIONS.forEach((a, i) => store.set('gesture.' + a.key, gestures[i]));
  sendGestures();
  showGestures();
}

function learnGesture(action) {
  learning = action;
  send({ type: 'gestureLearn', on: action >= 0 });
  showGestures();
}

function showGestures() {
  $('gestureRows').replaceChildren(...GESTURE_ACTIONS.map((a, i) => {
    const learn = el('button', { textContent: learning === i ? 'Cancel' : 'Learn', disabled: !node || !midi || (learning >= 0 && learning !== i),
      title: node && midi ? 'Play it on the MIDI keyboard: two to five keys together, or one key twice quickly' : 'Start the engine and connect a MIDI keyboard first' });
    learn.addEventListener('click', () => learnGesture(learning === i ? -1 : i));
    const clear = el('button', { textContent: 'Clear', disabled: learning >= 0 || !gestures[i] });
    clear.addEventListener('click', () => assignGesture(i, ''));
    const reset = el('button', { textContent: 'Default', disabled: learning >= 0 || gestures[i] === a.fallback });
    reset.addEventListener('click', () => assignGesture(i, a.fallback));
    return el('div', { className: 'row' }, el('label', { textContent: a.name }),
      el('div', { className: 'control' }, el('output', { textContent: learning === i ? 'play it now...' : describeGesture(gestures[i]) }), learn, clear, reset));
  }));
  for (const key of keys.values()) {
    key.classList.remove('gesture', 'twice');
    key.removeAttribute('title');
  }
  if (!$('gesturesOn').checked) return;
  gestures.forEach((text, i) => {
    for (const note of gestureKeys(text)) {
      const key = keys.get(note);
      if (!key) continue;
      key.classList.add('gesture');
      key.classList.toggle('twice', text.startsWith('double:') || key.classList.contains('twice'));
      key.title = `${key.title ? key.title + '\n' : ''}${GESTURE_ACTIONS[i].name}: ${describeGesture(text)}, on the MIDI keyboard`;
    }
  });
}

/// A gesture was played; `before`: the frame its first note came after.
function runGesture(action, before) {
  const name = GESTURE_ACTIONS[action]?.name;
  if (!name) return;
  message(`Gesture ${describeGesture(gestures[action])}: ${name.toLowerCase()}.`, 'good');
  if (action === 0) toggleRecording(before);
  else if (action === 1) saveTake(before);
  else togglePlay();
}

function buildGestures() {
  $('gesturesOn').checked = store.get('gesturesOn', true);
  $('gesturesOn').addEventListener('change', () => {
    store.set('gesturesOn', $('gesturesOn').checked);
    sendGestures();
    showGestures();
  });
  $('settings').addEventListener('close', () => { if (learning >= 0) learnGesture(-1); });
  showGestures();
}

// ---- Recording, takes and exports ----
// A recording is the sound as heard, gathered from the worklet; a take, what was played since the last long silence
// (always kept: nothing to press before), rendered again by a second engine away from the sound; an export, the open
// MIDI file rendered so. All of them stay in this page, listed until it closes, and are saved by their buttons.
const GESTURE_TAIL_SECONDS = 0.1; // an armed recording leaves out the notes of the gesture that armed it
const takes = new TakeLog();
let recording = null; // { wav, done, resolve }: the promise ends with the recording
let rendering = null; // { worker, item }
let unsaved = 0;      // recordings and takes not saved yet: leaving the page asks

function showRecorder() {
  if (!$('record')) return;
  $('record').disabled = !node;
  $('record').classList.toggle('on', !!recording);
  $('recordText').textContent = recording ? 'Stop' : 'Record';
  $('saveTake').disabled = !takes.events.length || !!rendering || !profile;
  $('exportMidi').disabled = !midiFile?.length || !!rendering || !profile;
  if (!recording) $('recordStatus').textContent = '';
}

/// Starts a recording, or stops the one running; from a gesture, `before` is where it began.
function toggleRecording(before) {
  if (!node) return;
  if (recording) { stopRecording(before); return; }
  let resolve;
  const done = new Promise((r) => { resolve = r; });
  recording = { wav: new WavFile(context.sampleRate), done, resolve };
  send({ type: 'record', atFirstNote: $('recordFirstNote').checked, after: before === undefined ? 0 : GESTURE_TAIL_SECONDS });
  $('recordStatus').textContent = $('recordFirstNote').checked ? 'Waiting for the first note...' : 'Recording';
  showRecorder();
}

function stopRecording(before) {
  if (!recording) return Promise.resolve();
  const { done } = recording;
  if (!recording.stopping) {
    recording.stopping = true;
    send({ type: 'recordStop', before });
  }
  return done;
}

const stamp = () => {
  const d = new Date(), two = (v) => String(v).padStart(2, '0');
  return `${d.getFullYear()}-${two(d.getMonth() + 1)}-${two(d.getDate())} ${two(d.getHours())}-${two(d.getMinutes())}-${two(d.getSeconds())}`;
};

function recorded({ start, frames }) {
  const { wav, resolve } = recording;
  recording = null;
  if (frames > 0) {
    const played = takes.span(start, start + frames);
    const item = addResult(`Recording ${stamp()}`, `${clock(frames / wav.rate)}, ${played.notes} notes`);
    item.offer('MIDI', '.mid', new Blob([takeMidi(played)], { type: 'audio/midi' }));
    item.sound(wav.finish(frames));
    message('Recorded: listen to it or save it under the player.', 'good');
  } else {
    message('Nothing recorded: no note was played.');
  }
  showRecorder();
  resolve();
}

/// A line of the list: its name, its sound to listen to, its files to save.
function addResult(name, about) {
  const actions = el('span', { className: 'control' });
  const remove = el('button', { textContent: 'Remove', title: 'Out of the list' });
  const title = el('span', { className: 'title', textContent: name }, el('small', { textContent: about }));
  const line = el('li', {}, title, actions, remove);
  const urls = [];
  let kept = false; // counted in `unsaved` until one of its files is saved
  const saved = () => { if (kept) { kept = false; unsaved--; } };
  const url = (blob) => { urls.push(URL.createObjectURL(blob)); return urls[urls.length - 1]; };
  const item = {
    line,
    offer(label, extension, blob) {
      const a = el('a', { className: 'button', href: url(blob), download: name + extension, textContent: `Save ${label}` });
      a.addEventListener('click', saved);
      actions.append(a);
      if (!kept) { kept = true; unsaved++; }
    },
    sound(blob) {
      actions.prepend(el('audio', { src: url(blob), controls: true, preload: 'metadata' }));
      item.offer(`WAV (${Math.max(0.1, blob.size / 1e6).toFixed(1)} MB)`, '.wav', blob);
    },
    remove() {
      saved();
      urls.forEach((u) => URL.revokeObjectURL(u));
      line.remove();
    },
  };
  remove.addEventListener('click', () => {
    if (rendering?.item === item) stopRendering();
    item.remove();
  });
  $('results').prepend(line);
  return item;
}

/// What was played since the last long silence: its MIDI at once, its sound once rendered.
function saveTake(before) {
  const take = takes.last(before);
  if (!take?.notes) { message('No take to save yet: play something first.'); return; }
  if (rendering) { message('An export is running: try again once it is done.', 'bad'); return; }
  const item = addResult(`Take ${stamp()}`, `${clock(take.seconds)}, ${take.notes} notes`);
  const midi = takeMidi(take);
  item.offer('MIDI', '.mid', new Blob([midi], { type: 'audio/midi' }));
  render(item, { midi: midi.buffer, rate: take.rate });
}

function exportMidi() {
  if (!midiFile?.length || rendering) return;
  const player = [...midiFile.parts.map((part, i) => ({ type: 'midiPart', part: i, on: part.enabled })),
    { type: 'midiTranspose', semitones: transposition }, { type: 'midiSpeed', factor: speedFactor() }];
  render(addResult(midiFile.name.replace(/[\\/:*?"<>|]+/g, ' -'), clock(midiFile.length / speedFactor())),
    { midi: midiFile.bytes.slice(0), rate: context?.sampleRate ?? 44100, player, speed: speedFactor() });
}

/// Renders MIDI with the piano as it is set now, in a worker with an engine of its own.
async function render(item, job) {
  if (!profile) return;
  const bar = el('progress', { max: 1 }), state = el('span', { className: 'dim', textContent: 'Preparing the piano...' });
  const waiting = el('span', { className: 'control' }, bar, state);
  item.line.querySelector('.title').after(waiting);
  const mine = { worker: null, item, waiting };
  rendering = mine;
  showRecorder();
  const fail = (text) => {
    if (rendering !== mine) return;
    stopRendering();
    message('The sound could not be rendered: ' + text, 'bad');
  };
  try {
    const wasm = await moduleBytes();
    if (impulse && impulse.rate !== job.rate) impulse = await decodeImpulse(impulse.name, impulse.bytes, job.rate);
    if (rendering !== mine) return; // removed meanwhile
    const worker = mine.worker = new Worker('render-worker.js', { type: 'module' });
    worker.onerror = (event) => fail(event.message || 'the worker did not start');
    worker.onmessage = ({ data }) => {
      if (rendering !== mine) return;
      if (data.type === 'progress') {
        bar.value = data.fraction;
        state.textContent = `Rendering ${Math.round(100 * data.fraction)} %`;
      } else if (data.type === 'done') {
        stopRendering();
        item.sound(data.file);
        message('The sound is ready: listen to it or save it under the player.', 'good');
      } else if (data.type === 'error') {
        fail(data.message);
      }
    };
    const copy = profile.bytes.slice(0);
    const commands = engineCommands(settings());
    if (impulse) commands.unshift({ type: 'impulse', channels: impulse.channels });
    worker.postMessage({ ...job, wasm, profile: copy, commands, fullLevel: $('exportFull').checked }, [copy]);
  } catch (error) { fail(error.message); }
}

function stopRendering() {
  rendering?.worker?.terminate();
  rendering?.waiting.remove();
  rendering = null;
  showRecorder();
}

function buildRecorder() {
  $('record').addEventListener('click', () => toggleRecording());
  $('saveTake').addEventListener('click', () => saveTake());
  $('exportMidi').addEventListener('click', exportMidi);
  for (const id of ['recordFirstNote', 'exportFull']) {
    $(id).checked = store.get(id, true);
    $(id).addEventListener('change', () => store.set(id, $(id).checked));
  }
  window.addEventListener('beforeunload', (event) => { if (recording || unsaved > 0) event.preventDefault(); });
  showRecorder();
}

// The settings dialog: a tab per subject, the last one opened remembered.
function buildSettingsDialog() {
  const dialog = $('settings');
  const show = (tab) => {
    document.querySelectorAll('.tab').forEach((t) => t.setAttribute('aria-selected', String(t.dataset.tab === tab)));
    document.querySelectorAll('.pane').forEach((p) => { p.hidden = p.dataset.pane !== tab; });
    store.set('settingsTab', tab);
  };
  document.querySelectorAll('.tab').forEach((t) => t.addEventListener('click', () => show(t.dataset.tab)));
  show(store.get('settingsTab', 'sound'));
  $('openSettings').addEventListener('click', () => dialog.showModal());
  $('closeSettings').addEventListener('click', () => dialog.close());
  dialog.addEventListener('click', (event) => { if (event.target === dialog) dialog.close(); }); // the backdrop
}

function buildSettings() {
  buildSettingsDialog();
  buildSliders();
  instrument.temperaments.forEach((name, i) => $('temperament').add(new Option(name, String(i))));
  for (let k = 0; k < 12; k++) $('temperamentRoot').add(new Option('on ' + noteName(k).slice(0, -2), String(k)));
  fillRooms('2');
  ROOM_POSITIONS.forEach((p, i) => $('roomPosition').add(new Option(p.name, String(i))));
  $('roomPosition').add(new Option('Custom', 'custom'));
  OPTIONS.forEach(([name, on], i) => {
    const label = document.createElement('label');
    label.innerHTML = `<input id="option${i}" type="checkbox"${on ? ' checked' : ''}> ${name}`;
    $('options').appendChild(label);
  });
  const saved = store.get('settings', null);
  fillRooms(String(saved?.roomPreset ?? 2));
  $('roomPosition').value = String(saved?.roomPosition ?? 0);
  $('roomDistance').value = saved?.room?.distance ?? (ROOM_POSITIONS[Number($('roomPosition').value)]?.distance ?? 1);
  $('roomKeep').checked = saved?.room?.keepLoudness ?? true;
  $('roomHeard').value = saved?.room?.headphones ? 'headphones' : 'speakers';
  if (saved?.pedal) {
    $('pedalMin').value = saved.pedal.min;
    $('pedalMax').value = saved.pedal.max;
    $('pedalShape').value = saved.pedal.shape;
  }
  if (saved) {
    $('volume').value = saved.volume;
    $('roomOn').checked = saved.room.on;
    $('roomLevel').value = saved.roomModel === ROOM_MODEL ? saved.room.levelDb : 0; // (the earlier model's level: not a trim)
    saved.options.forEach((on, i) => { $('option' + i).checked = on; });
    $('sympathetic').value = saved.sympathetic;
    $('unison').value = saved.unison ?? 100;
    $('absorption').value = saved.absorption ?? 50;
    $('a4').value = saved.a4;
    $('curveMax').value = saved.curveMax;
    $('temperament').value = String(saved.temperament ?? 0);
    $('temperamentRoot').value = String(saved.temperamentRoot ?? 0);
    for (const c of SLIDERS) $(c.id).value = String(saved.controls?.[c.id] ?? c.value);
    $('reverbOn').checked = saved.reverbOn ?? false;
  }
  $('roomPreset').addEventListener('change', () => { // one of one's own brings its level, distance and keep loudness
    const choice = roomChoice();
    if ($('roomPreset').value.startsWith('u') && choice) {
      $('roomLevel').value = choice.levelDb;
      $('roomDistance').value = choice.distance;
      $('roomKeep').checked = choice.keepLoudness;
      const i = ROOM_POSITIONS.findIndex((p) => Math.abs(p.distance - choice.distance) < 0.05);
      $('roomPosition').value = i >= 0 ? String(i) : 'custom';
    }
    $('roomDelete').disabled = !$('roomPreset').value.startsWith('u');
    apply();
  });
  $('roomPosition').addEventListener('change', () => {
    const p = ROOM_POSITIONS[Number($('roomPosition').value)];
    if (p) $('roomDistance').value = p.distance;
    apply();
  });
  $('roomDistance').addEventListener('input', () => {
    const d = Number($('roomDistance').value);
    const i = ROOM_POSITIONS.findIndex((p) => Math.abs(p.distance - d) < 0.05);
    $('roomPosition').value = i >= 0 ? String(i) : 'custom';
    apply();
  });
  $('roomKeep').addEventListener('change', apply);
  $('roomHeard').addEventListener('change', apply);
  $('roomSave').addEventListener('click', () => {
    const current = roomChoice();
    const name = (prompt('A name for this room and this listening position (an existing name is replaced):',
      $('roomPreset').value.startsWith('u') ? current.name : '') ?? '').trim();
    if (!name) return;
    const s = settings();
    const preset = { name, size: s.room.size, decay: s.room.decay, brightness: s.room.brightness, width: s.room.width,
                     levelDb: s.room.levelDb, distance: s.room.distance, keepLoudness: s.room.keepLoudness };
    const i = userRooms.findIndex((p) => p.name === name);
    if (i >= 0) userRooms[i] = preset; else userRooms.push(preset);
    store.set('userRooms', userRooms);
    fillRooms('u' + (i >= 0 ? i : userRooms.length - 1));
    apply();
  });
  $('roomDelete').addEventListener('click', () => {
    const v = $('roomPreset').value;
    if (!v.startsWith('u')) return;
    const p = userRooms[Number(v.slice(1))];
    if (!confirm(`Delete the preset "${p.name}"? The room as it sounds now stays.`)) return;
    userRooms.splice(Number(v.slice(1)), 1);
    store.set('userRooms', userRooms);
    // The room as it sounds: the built-in one with the same character, or the default.
    const same = ROOM_PRESETS.findIndex((r) => r.size === p.size && r.decay === p.decay);
    fillRooms(String(same >= 0 ? same : 2));
    apply();
  });
  for (const id of ['pedalMin', 'pedalMax', 'pedalShape'])
    $(id).addEventListener('change', apply);
  $('pedalLearn').addEventListener('click', () => {
    if (!pedalLearning) {
      pedalLearning = { min: 127, max: 0 };
      $('pedalLearn').textContent = 'Stop learning';
      return;
    }
    if (pedalLearning.max > pedalLearning.min) {
      $('pedalMin').value = pedalLearning.min;
      $('pedalMax').value = pedalLearning.max;
    }
    pedalLearning = null;
    $('pedalLearn').textContent = 'Learn range';
    apply();
  });
  for (const id of ['volume', 'roomOn', 'roomLevel', 'sympathetic', 'unison', 'absorption', 'a4', 'curveMax'])
    $(id).addEventListener('input', apply);
  for (const id of ['temperament', 'temperamentRoot']) $(id).addEventListener('change', apply);
  $('options').addEventListener('change', apply);
  buildReverb();
  buildPresets();
  $('octave').textContent = octave;
  $('velocityOut').textContent = velocity;
  apply(); // the values shown, before the engine runs too
}

// ---- The piano (the modal profile): the bar's chip, the steps before playing, the Piano card ----
function describeProfile() {
  $('profileLine').textContent = profile
    ? `${profile.name}, ${(profile.size / 1e6).toFixed(1)} MB` + (profile.notes ? ` (${profile.notes} notes x ${profile.layers} layers)` : '')
    : 'No piano yet';
  $('profileCredit').textContent = profile?.credit || ''; // a published profile's credit (CC-BY: shown where it plays)
  $('pianoName').textContent = profile ? profile.name : 'none yet';
  $('pianoChip').classList.toggle('missing', !profile);
  $('changePiano').textContent = profile ? 'Change the piano...' : 'Choose a piano...';
  showSteps();
  if ($('pianos').open) renderPianos();
}

/// The three steps before playing (a piano, the engine, the keys), and Start: usable once there is a piano, to stop
/// once running; the steps leave the page while the engine runs.
function showSteps() {
  const running = !!node, starting = tasks.has('start');
  const state = (id, value) => {
    for (const name of ['done', 'current', 'waiting']) $(id).classList.toggle(name, value === name);
  };
  state('step1', profile ? 'done' : 'current');
  state('step2', running ? 'done' : profile ? 'current' : 'waiting');
  state('step3', running ? 'current' : 'waiting');
  $('step1Text').textContent = profile
    ? `${profile.name}, kept in this browser.`
    : 'The piano the engine plays: a modal profile, measured from a sampled grand. It stays in this browser.';
  $('stepChoose').textContent = profile ? 'Change the piano...' : 'Choose a piano...';
  $('stepChoose').classList.toggle('primary', !profile);
  $('step2Text').textContent = starting ? 'Starting...'
    : profile ? 'The browser opens its audio output and the engine takes the piano.' : 'Once a piano is chosen.';
  const usable = running || (!!profile && !starting);
  $('start').disabled = !usable;
  $('stepStart').disabled = !usable;
  $('start').title = running ? 'Stop the engine' : profile ? 'Start the engine' : 'Choose a piano first';
  $('stepStart').classList.toggle('primary', !!profile && !running);
  $('steps').hidden = running;
}

/// A profile to play from now on: kept in this browser (IndexedDB) with its name and credit, sent to the engine.
async function useProfile(name, bytes, credit = '') {
  profile = { name, size: bytes.byteLength, bytes, credit };
  describeProfile();
  sendProfile(); // the engine first; keeping it in the browser takes a while for tens of MB
  task('save', `Keeping ${name} in this browser (${MB(bytes.byteLength)} MB)...`);
  try { await profileDb.put({ name, bytes, credit }); } catch { message('Kept for this session only (the browser refused to store it).'); }
  taskDone('save');
}

function sendProfile() {
  if (!node || !profile) return;
  task('engine', `Loading ${profile.name} into the engine (the sound pauses a moment)...`);
  const copy = profile.bytes.slice(0); // the page keeps its own
  send({ type: 'profile', bytes: copy }, [copy]);
}

$('profileFile').addEventListener('change', async (event) => {
  const file = event.target.files?.[0];
  event.target.value = ''; // the same file may be chosen again
  if (!file) return;
  await useProfile(file.name, await file.arrayBuffer());
  message(`${file.name}: ${node ? 'in the engine' : 'ready, Start plays it'}.`, 'good');
});

async function forgetProfile() {
  await profileDb.remove();
  profile = null;
  describeProfile();
  message('The piano is no longer kept in this browser.', 'good');
}

// ---- Published pianos: the profiles attached to PianoForge's releases ----
// A page cannot download a release asset from GitHub (no CORS header on it): the deployment
// (.github/workflows/pages.yml) copies each release's *.modal-profile.bin next to the page and lists them in
// profiles.json, each with its credit, size and SHA-256, checked here before the engine gets it.
let published = [];

async function listPublished() {
  try {
    const response = await fetch('profiles.json', { cache: 'no-cache' });
    if (!response.ok) return;
    const list = await response.json();
    if (Array.isArray(list)) published = list;
  } catch { /* a local server without it: only one's own file */ }
  if ($('pianos').open) renderPianos();
}

/// Downloads `url` (`size` bytes, when known), its progress in the header.
async function download(url, size, label) {
  const response = await fetch(url);
  if (!response.ok) throw new Error(`HTTP ${response.status}`);
  const total = size || Number(response.headers.get('Content-Length')) || 0;
  if (!response.body || !total) {
    task('download', `Downloading ${label}...`);
    return response.arrayBuffer();
  }
  let bytes = new Uint8Array(total), at = 0;
  const reader = response.body.getReader();
  for (;;) {
    const { done, value } = await reader.read();
    if (done) break;
    if (at + value.length > bytes.length) { // longer than said (a compressed length): room for the rest
      const larger = new Uint8Array(Math.max(bytes.length * 2, at + value.length));
      larger.set(bytes.subarray(0, at));
      bytes = larger;
    }
    bytes.set(value, at);
    at += value.length;
    task('download', `Downloading ${label}: ${Math.round(100 * at / total)} % (${MB(at)} of ${MB(total)} MB)`, at / total);
  }
  return at === bytes.length ? bytes.buffer : bytes.buffer.slice(0, at);
}

async function sha256(bytes) {
  const digest = new Uint8Array(await crypto.subtle.digest('SHA-256', bytes));
  return Array.from(digest, (b) => b.toString(16).padStart(2, '0')).join('');
}

async function loadPublished(entry) {
  if ($('pianos').open) setTimeout(renderPianos); // its buttons, while it loads
  try {
    message('');
    const bytes = await download(entry.file, entry.size, entry.name);
    task('download', `Checking ${entry.name} (SHA-256)...`);
    if (entry.sha256 && (await sha256(bytes)) !== entry.sha256) throw new Error('its SHA-256 is not the one published');
    taskDone('download');
    await useProfile(entry.name, bytes, entry.credit);
    message(`${entry.name}: ${node ? 'in the engine' : 'ready, Start plays it'}.`, 'good');
  } catch (error) {
    taskDone('download');
    message(`Cannot load ${entry.name}: ${error.message}`, 'bad');
  }
  if ($('pianos').open) renderPianos();
}

// ---- The browsers (the pianos, the MIDI gallery): a list on the left, the chosen item's card on the right ----
/// An element: el('p', { className: 'dim' }, 'text', child...); text is set as text, never as markup.
function el(tag, props = {}, ...children) {
  const node = Object.assign(document.createElement(tag), props);
  for (const child of children) if (child !== null && child !== undefined && child !== false) node.append(child);
  return node;
}
const link = (href, text) => el('a', { href, target: '_blank', rel: 'noopener', textContent: text });
const fact = (label, value) => el('div', { className: 'fact' }, el('dt', { textContent: label }), el('dd', { textContent: value }));

for (const dialog of document.querySelectorAll('dialog.modal')) {
  dialog.addEventListener('click', (event) => { if (event.target === dialog) dialog.close(); }); // the backdrop
  dialog.querySelectorAll('[data-close]').forEach((button) => button.addEventListener('click', () => dialog.close()));
}

let pianoChoice = 0;
const pianoEntries = () => [...published.map((entry) => ({ kind: 'published', ...entry })), { kind: 'own' }];

function openPianos() {
  const entries = pianoEntries();
  const inUse = entries.findIndex((e) => e.kind === 'published' && profile?.name === e.name);
  pianoChoice = inUse >= 0 ? inUse : 0;
  renderPianos();
  $('pianos').showModal();
}

function renderPianos() {
  const entries = pianoEntries();
  pianoChoice = Math.min(pianoChoice, entries.length - 1);
  const ownInUse = !!profile && !published.some((p) => p.name === profile.name);
  $('pianoList').replaceChildren(...entries.map((entry, i) => {
    const inUse = entry.kind === 'published' ? profile?.name === entry.name : ownInUse;
    const item = el('li', { className: 'item', role: 'option', tabIndex: -1 },
      el('span', { className: 'title', textContent: entry.kind === 'published' ? entry.name : 'A profile of your own' }),
      el('span', { className: 'meta' },
        el('span', { textContent: entry.kind === 'published' ? `${entry.piano}, ${MB(entry.size)} MB` : 'modal-profile.bin, from forge export' }),
        el('span', { className: 'badge', textContent: inUse ? 'in use' : '' })));
    item.setAttribute('aria-selected', String(i === pianoChoice));
    item.addEventListener('click', () => { pianoChoice = i; renderPianos(); });
    return item;
  }));
  const entry = entries[pianoChoice];
  const loading = tasks.has('download') || tasks.has('save');
  const progress = el('div', { id: 'pianoProgress', className: 'progress', hidden: true }, el('progress', { max: 1 }), el('span'));
  const startButton = !node && profile && el('button', { className: 'primary', textContent: 'Start the engine' });
  if (startButton) startButton.addEventListener('click', () => { $('pianos').close(); if (!context) $('start').click(); });
  let card;
  if (entry.kind === 'published') {
    const inUse = profile?.name === entry.name;
    const load = el('button', { className: inUse ? '' : 'primary', textContent: inUse ? 'Load it again' : 'Load this piano', disabled: loading });
    load.addEventListener('click', () => loadPublished(entry));
    card = [
      el('p', { className: 'eyebrow', textContent: `Published with PianoForge ${entry.release}` }),
      el('h3', { textContent: entry.name }),
      el('p', { className: 'by', textContent: entry.piano }),
      el('dl', { className: 'facts' }, fact('Size', `${MB(entry.size)} MB`), fact('Release', entry.release),
        fact('Licence', (entry.license || '').replace(/-/g, ' '))),
      progress,
      el('div', { className: 'actions' }, load, inUse && startButton),
      el('div', { className: 'credit' }, el('p', { textContent: entry.credit }),
        el('p', {}, 'Licence: ', link(entry.license_url, entry.license), entry.source ? ', sources: ' : '', entry.source && link(entry.source, entry.source.replace(/^https?:\/\//, '')))),
    ];
  } else {
    const choose = el('button', { className: ownInUse ? '' : 'primary', textContent: 'Choose a file...' });
    choose.addEventListener('click', () => $('profileFile').click());
    const forget = profile && el('button', { textContent: 'Forget the piano kept here' });
    if (forget) forget.addEventListener('click', forgetProfile);
    card = [
      el('p', { className: 'eyebrow', textContent: 'Your own' }),
      el('h3', { textContent: 'A profile of your own' }),
      el('p', { className: 'by', textContent: ownInUse ? `In use: ${profile.name}` : 'A modal-profile.bin, measured from a sample bank' }),
      el('div', { className: 'actions' }, choose, forget, ownInUse && startButton),
      el('div', { className: 'credit' },
        el('p', { textContent: 'pianoforge-profile build measures one from any SFZ bank (docs/building-a-profile.md); forge export writes it.' }),
        el('p', { textContent: 'It stays in this browser: it is never uploaded. A profile follows the licence of the bank it was measured from.' })),
    ];
  }
  $('pianoDetail').replaceChildren(...card.filter(Boolean));
  showTasks(); // the progress, if a download runs
}

// ---- Start: the audio context, the worklet, the module ----
/// The module: the one with fused multiply-adds (about 30 % less work for the resonators) where the browser takes it
/// (WebAssembly's relaxed SIMD), the other one elsewhere.
let moduleKept = null;
function moduleBytes() {
  const get = async (name) => {
    const response = await fetch(name);
    if (!response.ok) throw new Error(`${name}: HTTP ${response.status}`);
    return response.arrayBuffer();
  };
  moduleKept ??= get('pianoforge-relaxed.wasm').then((bytes) => {
    if (!WebAssembly.validate(bytes)) throw new Error('no relaxed SIMD');
    return bytes;
  }).catch(() => get('pianoforge.wasm'));
  moduleKept.catch(() => { moduleKept = null; }); // (offline: another try next time)
  return moduleKept;
}

$('start').addEventListener('click', async () => {
  if (!context && !profile) { openPianos(); return; } // (disabled then; a click that gets here asks for a piano)
  if (context) { // a second click: stop
    if (recording) await Promise.race([stopRecording(), new Promise((r) => { setTimeout(r, 2000); })]);
    recording = null;
    learnGesture(-1);
    send({ type: 'allSoundOff' });
    await context.close();
    context = node = null;
    taskDone('engine');
    $('start').textContent = 'Start';
    $('engineLine').textContent = 'Stopped';
    showSteps();
    showRecorder();
    showGestures();
    return;
  }
  $('start').disabled = true;
  $('engineLine').textContent = 'Starting...';
  task('start', 'Starting the audio...');
  try {
    // At the profile's rate (44.1 kHz): the attack residual plays as recorded, and the engine does not work for a
    // device set to 96 or 192 kHz (the browser converts to the device's rate). Otherwise, the browser's own rate.
    try {
      context = new AudioContext({ latencyHint: 'interactive', sampleRate: 44100 });
    } catch {
      context = new AudioContext({ latencyHint: 'interactive' });
    }
    await context.audioWorklet.addModule('worklet.js');
    task('start', 'Starting the engine (WebAssembly)...');
    const wasm = await moduleBytes();
    node = new AudioWorkletNode(context, 'pianoforge', {
      numberOfInputs: 0,
      outputChannelCount: [2],
      processorOptions: { wasm },
    });
    node.connect(context.destination);
    node.port.onmessage = ({ data }) => received(data);
    $('start').textContent = 'Stop';
    connectMidiIfAllowed(); // (asking would put the browser's MIDI question over the page: a button asks)
  } catch (error) {
    taskDone('start');
    $('engineLine').textContent = 'Stopped';
    message('Cannot start the audio: ' + error.message, 'bad');
    context = node = null;
  } finally {
    showSteps();
  }
});

// The output latency, read once the sound runs, outside the engine's messages. Firefox's outputLatency waits on its
// audio thread: read as the engine says "ready" (the thread still starting it), it froze the page for good (Firefox
// 161, reproduced). Firefox's is therefore not read; its base latency only.
const firefox = /firefox/i.test(navigator.userAgent);
function showLatency() {
  const say = () => {
    if (!context || context.state !== 'running') return;
    const latency = (context.baseLatency || 0) + (firefox ? 0 : context.outputLatency || 0);
    stage?.setLatency(firefox ? latency : context.outputLatency || latency); // (the worklet's own blocks are counted there: 14 to 20 ms late with both)
    $('latencyLine').textContent = firefox
      ? 'Output latency: Firefox does not report it safely (its own, plus the system\'s)'
      : latency > 0 ? `Output latency about ${(latency * 1000).toFixed(0)} ms (browser and system)` : 'Output latency: not reported by this browser';
  };
  $('latencyLine').textContent = 'Output latency: measured once the sound runs';
  setTimeout(say, 1500);
}
// The 3D piano's picture follows what the browser says it plays (Firefox's word may wait on its audio thread too: not asked).
if (!firefox) setInterval(() => { if (stage && context?.state === 'running') stage.hear(context.getOutputTimestamp?.()); }, 250);

function received(data) {
  switch (data.type) {
    case 'ready': {
      taskDone('start');
      $('engineLine').textContent = 'Modal engine running';
      $('audioLine').textContent = `${(data.sampleRate / 1000).toFixed(1)} kHz, blocks of 128 (the browser converts to the device's rate)`;
      showLatency();
      stage?.listenTo(node, data.sampleRate);
      takes.clear(data.sampleRate);
      sendImpulse();
      sendGestures();
      showGestures();
      showRecorder();
      apply();
      send({ type: 'midiSpeed', factor: speedFactor() });
      send({ type: 'midiLoop', on: $('midiLoop').checked });
      if (midiFile) send({ type: 'midiFile', bytes: midiFile.bytes.slice(0) }); // opened before the start
      if (profile) sendProfile();
      else message('Choose modal-profile.bin to hear the piano.');
      break;
    }
    case 'profile':
      taskDone('engine');
      if (data.ok) {
        profile.notes = data.notes;
        profile.layers = data.layers;
        describeProfile();
        message(`Ready (the piano loaded in ${(data.ms / 1000).toFixed(1)} s): play the keyboard, the mouse, the computer keyboard or a MIDI keyboard.`, 'good');
      } else {
        message('The profile did not load: ' + data.error, 'bad');
      }
      break;
    case 'midiFile':
      if (data.ok) {
        Object.assign(midiFile, data);
        filePosition = 0;
        filePlaying = false;
        $('midiName').textContent = `${midiFile.name}   (${data.notes} notes, ${data.tracks} ${data.tracks === 1 ? 'track' : 'tracks'})`;
        transposition = 0; // a new file starts untransposed
        showTranspose();
        showParts();
        $('midiName').classList.remove('dim');
        if (pendingPlay) { // asked from the gallery: it plays now
          pendingPlay = false;
          togglePlay();
          message(`Playing ${midiFile.name} (Ctrl+Space pauses, the gallery chooses another).`, 'good');
        } else {
          message(`Opened ${midiFile.name}: Ctrl+Space plays it, with its own velocities.`, 'good');
        }
      } else {
        midiFile = null;
        message('Cannot open the MIDI file: ' + data.error, 'bad');
      }
      showPlayer();
      break;
    case 'played': takes.add(data.played); break;
    case 'sound': recording?.wav.add(data.samples); break;
    case 'recorded': if (recording) recorded(data); break;
    case 'gesture': runGesture(data.action, data.before); break;
    case 'gestureLearned': {
      const action = learning;
      learning = -1;
      if (action >= 0) assignGesture(action, data.text);
      break;
    }
    case 'info':
      takes.add(data.played);
      if (recording && data.recorded)
        $('recordStatus').textContent = data.recorded.waiting ? 'Waiting for the first note...' : `Recording ${clock(data.recorded.seconds)}`;
      $('voicesLine').textContent = `${data.voices} ${data.voices === 1 ? 'voice' : 'voices'} of 64, ${data.resonators.toLocaleString('en')} resonators`;
      if (data.lastNote >= 0)
        $('noteLine').textContent = `Last note ${data.lastNote}, velocity ${data.lastVelocity} (layer ${data.lastLayer})`;
      const depth = data.pedalValue / 127; // the pedal's travel, as the engine receives it
      $('pedal').classList.toggle('on', depth >= 1);
      $('pedal').classList.toggle('partial', depth > 0 && depth < 1);
      $('pedal').style.setProperty('--depth', `${Math.round(depth * 100)}%`);
      $('pedal').textContent = depth > 0 && depth < 1 ? `Pedal ${Math.round(depth * 100)} %` : 'Pedal';
      $('sostenuto').classList.toggle('on', data.sostenuto);
      $('soft').classList.toggle('on', data.soft);
      $('meterFill').style.width = `${Math.min(100, Math.max(0, (20 * Math.log10(data.peak + 1e-9) + 60) / 60 * 100))}%`;
      filePosition = data.file.position;
      filePlaying = data.file.playing;
      showFileKeys(data.file.keys);
      showPlayer();
      break;
    case 'error':
      taskDone('start');
      taskDone('engine');
      message('The engine did not start: ' + data.message, 'bad');
      break;
    default:
      break;
  }
}

// ---- The piano in 3D (stage.js): over the keyboard, when it is asked for ----
function stageLook() { return { mood: Number($('stageMood').value), ...HANDS[Number($('stageHands').value)].look, handsIdle: Number($('stageIdle').value), smoothing: 1 }; }

const STAGE_WAITS = [1, 3, 8, 20]; // seconds before each new try, when its files did not arrive
let stageTries = 0, stageRetry = 0;

function hideStage() {
  clearTimeout(stageRetry);
  stageRetry = 0;
  stage?.close();
  stage = null;
}

/** Its files did not arrive, or the card let it go: from the start again, by itself some times, then when one asks. */
function stageAgain(why) {
  hideStage();
  const wait = STAGE_WAITS[stageTries++];
  $('stageStatus').textContent = `It cannot be shown: ${why}. ` + (wait ? `Trying again in ${wait} s...` : 'Click to try again.');
  $('stageShow').textContent = 'Try again';
  $('stageFull').disabled = true;
  if (wait) stageRetry = setTimeout(showStage, 1000 * wait);
}
addEventListener('online', () => { if (stageRetry) showStage(); }); // (the network is back: no need to wait)

function showStage() {
  const view = $('stageView');
  clearTimeout(stageRetry);
  stageRetry = 0;
  if (stage) {
    hideStage();
    stageTries = 0;
  } else {
    view.hidden = false;
    stage = new Stage(view, stageLook(), stageSaid);
    $('stageStatus').textContent = 'Preparing it: some seconds the first time...';
    if (midiFile) { // opened already
      stage.follow({ type: 'midiFile', bytes: midiFile.bytes.slice(0) });
      (midiFile.parts ?? []).forEach((part, i) => stage.follow({ type: 'midiPart', part: i, on: part.enabled }));
      stage.follow({ type: 'midiTranspose', semitones: transposition });
    }
    if (node && context) {
      stage.listenTo(node, context.sampleRate);
      showLatency();
    }
  }
  view.hidden = !stage;
  $('stageShow').textContent = stage ? 'Hide' : 'Show the piano in 3D';
  $('stageFull').disabled = !stage;
  if (!stage) $('stageStatus').textContent = '';
}

function stageSaid(data) {
  if (data.type === 'started') $('stageStatus').title = data.card;
  else if (data.type === 'state' && data.state === 'wrong' && data.again) stageAgain(data.message);
  else if (data.type === 'state')
    $('stageStatus').textContent = data.state === 'wrong' ? 'It cannot be shown: ' + data.message : data.state === 'preparing' ? 'Preparing the mood...' : '';
  else if (data.type === 'pace') {
    stageTries = 0; // (it is drawn: another cut starts from the first wait)
    $('stageStatus').textContent = `${data.perSecond.toFixed(0)} pictures a second, ${data.width} x ${data.height}`;
  }
}

function buildStage() {
  MOODS.forEach((name, i) => $('stageMood').add(new Option(name, String(i))));
  HANDS.forEach((h, i) => $('stageHands').add(new Option(h.name, String(i))));
  IDLE.forEach((i) => $('stageIdle').add(new Option(i.name, String(i.seconds))));
  $('stageMood').value = String(store.get('stageMood', 12));
  $('stageHands').value = String(store.get('stageHands', 2));
  $('stageIdle').value = String(store.get('stageIdle', IDLE[0].seconds));
  for (const id of ['stageMood', 'stageHands', 'stageIdle'])
    $(id).addEventListener('change', () => {
      store.set(id, Number($(id).value));
      stage?.setLook(stageLook());
      $(id).blur(); // (the computer keyboard plays)
    });
  $('stageShow').addEventListener('click', showStage);
  $('stageFull').addEventListener('click', () => $('stageView').requestFullscreen?.());
}

// ---- Page start ----
buildKeyboard();
buildStage();
buildSettings();
buildGestures();
buildPlayer();
buildRecorder();
listPublished();
loadLibrary();
connectMidiIfAllowed(); // keyboards already allowed (no question asked); else the button
task('stored', 'Reading the piano kept in this browser...');
profileDb.get().then((entry) => {
  taskDone('stored');
  if (entry && !profile) { // (unless one was loaded meanwhile)
    profile = { name: entry.name, size: entry.bytes.byteLength, bytes: entry.bytes, credit: entry.credit || '' };
    sendProfile(); // when the engine was started meanwhile
  }
  describeProfile();
});
