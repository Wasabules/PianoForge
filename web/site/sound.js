// SPDX-License-Identifier: AGPL-3.0-or-later

// The sound's settings: the sliders, what a preset does to them, and the engine's commands they make (for the audio
// worklet and for an export alike). The ranges, the names and the defaults are the application's (EnginePanel,
// TonePanel); the presets themselves come from the engine (instrument.json). No page here: tested alone (web/tests).
const dB = (v) => `${v > 0 ? '+' : ''}${v} dB`;
const percent = (v) => `${v} %`;
const times = (v) => `${Number(v).toFixed(2)} x`;
export const DRY_OFF_DB = -40;

/** The sliders the page builds: `key` is the setting's name in a preset, `scale` what its value is multiplied by here. */
export const SLIDERS = [
  { group: 'voicing', id: 'voicingBass', key: 'voicingBassDb', label: 'Bass (A0)', min: -18, max: 12, step: 0.5, value: 0, show: dB },
  { group: 'voicing', id: 'voicingMiddle', key: 'voicingMiddleDb', label: 'Middle (C4)', min: -18, max: 12, step: 0.5, value: 0, show: dB },
  { group: 'voicing', id: 'voicingTreble', key: 'voicingTrebleDb', label: 'Treble (C8)', min: -18, max: 12, step: 0.5, value: 0, show: dB,
    note: 'Below 0 dB the hammers are needled: softer, rounder. Above, hardened: brighter. 0 dB: the sound as measured.' },
  { group: 'voicing', id: 'voicingFollow', key: 'voicingVelocity', scale: 100, label: 'Follows the velocity', min: 0, max: 100, step: 1, value: 60, show: percent,
    note: '0 %: the same at every velocity; 100 %: in proportion to it (a needled felt changes the forte most).' },
  { group: 'voicing', id: 'voicingCorner', key: 'voicingCorner', label: 'From partial', min: 2, max: 10, step: 0.5, value: 4, show: String,
    note: 'Where the change sets in, in partials of the note, up to middle C; it comes down above. Lower reaches more of the tone.' },

  { group: 'touch', id: 'dynamicRange', key: 'dynamicRange', scale: 100, label: 'Dynamic range', min: 25, max: 150, step: 1, value: 100, show: percent,
    note: 'How far the pianissimo is below the fortissimo: 100 % as measured, 50 % half as far (a quiet room).' },
  { group: 'touch', id: 'sustainLength', key: 'sustainLength', label: 'Sustain length', min: 0.25, max: 4, step: 0.01, value: 1, show: times,
    note: 'The strings\' decay times: 1 x as measured, 0.5 x a drier, shorter tone.' },
  { group: 'touch', id: 'damperRate', key: 'damperRate', label: 'Damper speed', min: 0.2, max: 5, step: 0.01, value: 1, show: times,
    note: 'How fast the dampers stop the strings once a key is let go: 0.5 x a slower release, 2 x a quicker one.' },
  { group: 'touch', id: 'attackSoft', key: 'attackSoftDb', label: 'Attack', min: -24, max: 12, step: 0.5, value: 0, show: dB,
    note: 'The strike\'s brightness: below 0 dB a softer, rounder attack; above, a harder one. The sound after it stays.' },
  { group: 'touch', id: 'attackLength', key: 'attackSoftMs', label: 'Attack length', min: 5, max: 300, step: 1, value: 40, show: (v) => `${v} ms` },
  { group: 'touch', id: 'lid', key: 'lidOpen', scale: 100, label: 'Lid', min: 0, max: 100, step: 1, value: 100,
    show: (v) => (Number(v) >= 100 ? 'Open' : Number(v) === 50 ? 'Half stick' : Number(v) <= 0 ? 'Closed' : `${v} % open`),
    note: 'Closing it takes the treble down, up to 9 dB, and the whole sound a little.' },

  { group: 'tone', id: 'toneBass', key: 'toneBassDb', label: 'Bass (120 Hz)', min: -12, max: 12, step: 0.5, value: 0, show: dB },
  { group: 'tone', id: 'tonePresence', key: 'tonePresenceDb', label: 'Presence (2.5 kHz)', min: -12, max: 12, step: 0.5, value: 0, show: dB,
    note: 'Where a piano can sound hard (down) or recessed (up).' },
  { group: 'tone', id: 'toneAir', key: 'toneAirDb', label: 'Air (10 kHz)', min: -12, max: 12, step: 0.5, value: 0, show: dB },

  { group: 'reverb', id: 'reverbWet', key: 'convolutionWetDb', label: 'Reverb level', min: -40, max: 6, step: 0.5, value: -12, show: dB },
  { group: 'reverb', id: 'reverbDry', key: 'convolutionDryDb', label: 'Room level beside it', min: DRY_OFF_DB, max: 0, step: 0.5, value: 0,
    show: (v) => (Number(v) <= DRY_OFF_DB ? 'None' : dB(v)), note: 'The piano and the room beside the reverb; at the lowest, the reverb alone.' },
];

/** The other settings a preset governs: the page's own controls, their defaults, their names in a preset. */
const OTHERS = [
  { id: 'option0', key: 'modalBody', value: true }, { id: 'option1', key: 'modalResidual', value: true },
  { id: 'option2', key: 'modalSympathetic', value: true }, { id: 'option3', key: 'modalHeldKeys', value: true },
  { id: 'option4', key: 'modalPedalCatch', value: true }, { id: 'option5', key: 'modalReleaseNoise', value: true },
  { id: 'sympathetic', key: 'sympatheticDb', value: 0 }, { id: 'unison', key: 'unisonSpread', scale: 100, value: 100 },
  { id: 'absorption', key: 'restrikeAbsorption', scale: 100, value: 50 },
  { id: 'reverbOn', key: 'convolutionOn', value: false },
  { id: 'roomOn', key: 'roomOn', value: true }, { id: 'roomKeep', key: 'roomKeepLoudness', value: true },
  { id: 'roomLevel', key: 'roomLevel', value: 0 }, { id: 'roomDistance', key: 'roomDistance', value: 1 },
  { id: 'roomPreset', key: 'roomPreset', choice: true, value: '2' }, { id: 'roomPosition', key: 'roomPosition', choice: true, value: '0' },
];
export const SOUND = [...SLIDERS, ...OTHERS];

/** What a factory preset sets, control by control: what it does not name goes back to its default. */
export function presetControls(preset) {
  const out = {};
  for (const c of SOUND) {
    const v = preset.values[c.key];
    out[c.id] = v === undefined ? c.value
      : c.choice ? String(v - 1) // (counted from 1 in a preset)
      : typeof c.value === 'boolean' ? Boolean(v)
      : Math.round(v * (c.scale ?? 1) * 1e6) / 1e6;
  }
  return out;
}

/** The names of a preset the page does not know (none: tested), but the room model's version. */
export const unknownKeys = (preset) => Object.keys(preset.values).filter((key) => key !== 'roomModel' && !SOUND.some((c) => c.key === key));

/** The page's settings as the engine's commands. */
export function engineCommands(s) {
  const c = s.controls;
  return [
    { type: 'volume', db: s.volume },
    { type: 'room', ...s.room },
    ...s.options.map((on, option) => ({ type: 'option', option, on })),
    { type: 'sympathetic', db: s.sympathetic },
    { type: 'unison', spread: s.unison / 100 },
    { type: 'absorption', share: s.absorption / 100 },
    { type: 'voicing', bass: c.voicingBass, middle: c.voicingMiddle, treble: c.voicingTreble, velocity: c.voicingFollow / 100, corner: c.voicingCorner },
    { type: 'touch', dynamicRange: c.dynamicRange / 100, sustain: c.sustainLength, dampers: c.damperRate, attackDb: c.attackSoft,
      attackMs: c.attackLength, lid: c.lid / 100 },
    { type: 'tone', bass: c.toneBass, presence: c.tonePresence, air: c.toneAir },
    { type: 'reverb', on: s.reverbOn, wetDb: c.reverbWet, dryDb: c.reverbDry },
    { type: 'tuning', a4: s.a4, temperament: s.temperament, root: s.temperamentRoot },
    { type: 'curve', inputMin: 1, inputMax: s.curveMax, points: [0, 0.25, 0.5, 0.75, 1] },
  ];
}

// ---- Piano gestures ----
export const GESTURE_ACTIONS = [ // as the application's (GesturesPanel.h), less OBS's; in the worklet's order
  { key: 'record', name: 'Record / stop', fallback: 'chord:21,22,23' },
  { key: 'saveTake', name: 'Save the last take', fallback: 'double:108' },
  { key: 'playPause', name: 'Play / pause the MIDI file', fallback: 'double:21' },
];
const NOTE_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
export const noteName = (n) => NOTE_NAMES[n % 12] + (Math.floor(n / 12) - 1);
export const gestureKeys = (text) => (text ? text.split(':')[1].split(',').map(Number) : []);
export function describeGesture(text) {
  const names = gestureKeys(text).map(noteName);
  if (!names.length) return 'none';
  return text.startsWith('double:') ? `${names[0]} twice` : `${names.join(' + ')} together`;
}
