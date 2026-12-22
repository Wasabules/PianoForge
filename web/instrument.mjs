// SPDX-License-Identifier: AGPL-3.0-or-later

// Writes the instrument's tables (engine/include/pianoforge/instrument.hpp) for the page, from the module it plays with:
//   node web/instrument.mjs pianoforge.wasm instrument.json
import fs from 'node:fs';

const [, , wasm, output] = process.argv;
const pf = new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(wasm)), { env: { emscripten_notify_memory_growth() {} } }).exports;
pf._initialize?.();
const start = pf.pf_instrument();
const bytes = new Uint8Array(pf.memory.buffer);
const json = new TextDecoder().decode(bytes.slice(start, bytes.indexOf(0, start)));
JSON.parse(json); // (a mistake stops the build here, not the page later)
fs.writeFileSync(output, json);
