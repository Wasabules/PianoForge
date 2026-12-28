// SPDX-License-Identifier: AGPL-3.0-or-later

// Which finger plays what and how the hands go about, for the piano in 3D (stage-worker.js): a second or three for a long piece,
// here, so that no picture waits for it. The same module, of which nothing is drawn.
import create from './stage-module.js';

const loading = create();
loading.catch(() => postMessage(null)); // its program did not arrive: another is started
onmessage = async ({ data }) => {
  const module = await loading;
  const pointer = module._malloc(Math.max(1, data.length));
  module.HEAPU8.set(data, pointer);
  const length = module._pfs_plan(pointer, data.length);
  module._free(pointer);
  const from = module._pfs_plan_at();
  const plan = module.HEAPU8.slice(from, from + length);
  postMessage(plan, [plan.buffer]);
};
