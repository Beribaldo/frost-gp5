// All BASS / All GTR in the editor: every INSTR switch of the chain (and BLEND's PICKUP BASS) in one step, one undo
// step, and nothing for a block the pedal answers without the switch. Host evidence only.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { LiveView, loadCatalog } from '../../web/live.js';
const catalog = JSON.parse(readFileSync(new URL('../../web/effects.json', import.meta.url)));
globalThis.fetch = async () => ({ json: async () => catalog });
await loadCatalog();
const SCREAM = 9, BLEND = 30, BLUESY = 10, GAIN = 0;
assert.equal(catalog.effects[SCREAM].params[4].name, 'INSTR');
assert.deepEqual(catalog.effects[BLEND].params[4].labels, ['SINGLE', 'HUMBKR', 'BASS']);
function view(editable = true) {
  const v = Object.create(LiveView.prototype), writes = [];
  Object.assign(v, {
    paused: false, busy: false, edits: 0, pending: new Map(), hist: { undo: [], redo: [] }, selected: 0,
    vals: {
      0: { type: SCREAM, enabled: true, values: [50, 50, 50, 0, 0] },
      1: { type: BLEND, enabled: true, values: [50, 50, 50, 50, 1] },
      2: { type: GAIN, enabled: true, values: [0, 0] },
      3: { type: BLUESY, enabled: true, values: [40, 50, 50] },   // an earlier Frost: no INSTR on this block
    },
    chainState: { ready: true, editable, revision: 1, types: [SCREAM, BLEND, GAIN, BLUESY], order: [2, 0, 3, 1], enabled: [1, 1, 1, 1] },
    ui: { edited() {}, refused: t => { throw new Error(t); }, changed() {} },
    emitHistory() {}, mirror() {}, select: async () => {},
    strip: { children: [], textContent: '' }, inspector: { textContent: '' },
    live: { setParam: async (...a) => { writes.push(a); return true; }, slot: async () => null },
  });
  return { v, writes };
}
const settle = async v => { while (v.paramWork) await v.paramWork; };
{
  const { v, writes } = view();
  assert.deepEqual(v.bassSwitches().map(x => [x.s, x.p, x.bass]), [[0, 4, 1], [1, 4, 2]]);
  assert.equal(v.allBass, false);
  assert.equal(v.allInstr(), 2); await settle(v);
  assert.deepEqual(writes, [[0, 4, 1], [1, 4, 2]]);
  assert.equal(v.vals[0].values[4], 1); assert.equal(v.vals[1].values[4], 2); assert.deepEqual(v.vals[3].values, [40, 50, 50]);
  assert.equal(v.allBass, true); assert.equal(v.hist.undo.length, 1); assert.equal(v.hist.undo[0].kind, 'many');
  // Pressed again: all back to GTR, BLEND to SINGLE.
  writes.length = 0; assert.equal(v.allInstr(), 2); await settle(v);
  assert.deepEqual(writes, [[0, 4, 0], [1, 4, 0]]); assert.equal(v.allBass, false); assert.equal(v.hist.undo.length, 2);
  // Undo twice: BASS again, then each switch as it was (BLEND on HUMBKR).
  writes.length = 0; assert.equal(await v.undo(), true); await settle(v);
  assert.deepEqual(writes.sort(), [[0, 4, 1], [1, 4, 2]]);
  writes.length = 0; assert.equal(await v.undo(), true); await settle(v);
  assert.deepEqual(writes.sort(), [[0, 4, 0], [1, 4, 1]]);
  assert.equal(v.vals[1].values[4], 1); assert.equal(v.canUndo, false); assert.equal(v.canRedo, true);
  writes.length = 0; assert.equal(await v.redo(), true); await settle(v);
  assert.deepEqual(writes.sort(), [[0, 4, 1], [1, 4, 2]]);
  // A block already on BASS is not written again.
  v.vals[0].values[4] = 0; writes.length = 0; assert.equal(v.allInstr(true), 1); await settle(v);
  assert.deepEqual(writes, [[0, 4, 1]]);
}
// A busy pedal (menu or transfer) or a chain without a bass switch changes nothing.
{
  const { v, writes } = view(false);
  assert.equal(v.allInstr(), 0); assert.equal(v.pending.size, 0); assert.equal(writes.length, 0);
  const w = view(); w.v.chainState.order = [2]; assert.equal(w.v.allBass, false); assert.equal(w.v.allInstr(), 0);
}
console.log('live_all_bass ok');
