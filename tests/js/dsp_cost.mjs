// The approximate DSP cost of each effect: every effect carries one, QUALITY / MODE costs match the knob's positions,
// and the room left follows the pedal's own admission rules (firmware/protocol/slots.c).
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { addCost, chainCost, costList, costText, loadedCost, percent, refusal, roomFor } from '../../web/dsp_cost.js';
const cat = JSON.parse(readFileSync(new URL('../../web/effects.json', import.meta.url)));
const { block, base, limit } = cat.dsp, E = 255;
assert.ok(base > 0 && base < limit && limit < block);
for (const [id, e] of Object.entries(cat.effects)) {
  assert.ok(Number.isInteger(e.load) && e.load > 0 && e.load < block, `${id} ${e.short}`);
  const quality = e.params.findIndex(p => p.name === 'QUALITY');
  if (quality >= 0) assert.equal(e.loadBy?.param, quality, `${e.short}: QUALITY has its costs`);
  if (e.loadBy) assert.equal(e.loadBy.costs.length, e.params[e.loadBy.param].labels.length, e.short);
  assert.match(costText(cat, e), /≈\d+/);
}
const by = s => Object.entries(cat.effects).find(([, e]) => e.short === s);
// STD before HQ whatever the switch's order; a costlier HQ.
assert.match(costText(cat, by('REVERB')[1]), /^STD ≈29% · HQ ≈42%$/);   // pedal-measured 2026-12-17
assert.match(costText(cat, by('NAM')[1]), /^STD ≈15% · HQ ≈28%$/);
assert.match(costText(cat, by('SPACE')[1]), /^≈15–25% DSP$/);
assert.match(costList(cat, by('SPACE')[1]), /^ROOM ≈15% DSP, HALL/);
// The chain: the empty board's cost, then each block at its present quality.
const none = Array(9).fill(E), [rt, rev] = by('REVERB'), types = [Number(rt), ...none.slice(1)];
assert.equal(chainCost(cat, none), base);
const std = [...rev.params.map(p => p.initial)], hq = [...std]; hq[rev.loadBy.param] = 1;
assert.equal(chainCost(cat, types, { 0: { type: Number(rt), values: std } }), base + rev.loadBy.costs[0]);
assert.equal(chainCost(cat, types, { 0: { type: Number(rt), values: hq } }), base + rev.loadBy.costs[1]);
assert.equal(chainCost(cat, types, { 0: { type: 4, values: [1] } }), base + rev.load, 'values of another effect are not used');
assert.equal(loadedCost(rev, undefined), rev.load);
// Room: the block being replaced gives its cost back; a NAM is admitted at STANDARD when ENHANCED does not fit.
const [ot, oct] = by('OCTAVE'), [nt, nam] = by('NAM'), full = [Number(ot), ...none.slice(1)];
assert.equal(roomFor(cat, full, {}, 0).left, percent(cat, limit - base));
assert.equal(roomFor(cat, full, {}, 0).fits(ot, oct), true);
assert.equal(roomFor(cat, full, {}, 1).fits(ot, oct), false);
assert.equal(addCost(nt, nam), Math.min(...nam.loadBy.costs));
// One delay-memory effect at a time (DIGI, SHIMMER, REVERSE, LOFI ...), whatever the DSP left; REVERB has its own room.
// 2026-12-20: except a tail delay (DIGI, TAPE, BBD, PING) beside an owner that leaves room (SHIMMER, LOFI ...).
const id = s => Number(by(s)[0]), chain = (...s) => [...s.map(id), ...Array(9 - s.length).fill(E)];
for (const s of ['TAPE', 'BBD', 'PING', 'DELAY', 'DUALECHO', 'TAPESTOP']) assert.deepEqual(refusal(cat, chain('DIGI'), {}, 1, id(s)), { kind: 'shared', with: id('DIGI') }, s);
for (const s of ['REVERSE', 'LOFI', 'DUCKVERB', 'SHIMMER', 'FREEZE', 'PITCHDLY', 'VERBITY2', 'CLEARCOAT']) {
  assert.equal(refusal(cat, chain('DIGI'), {}, 1, id(s)), null, s);
  assert.equal(refusal(cat, chain(s), {}, 1, id('TAPE')), null, s);
  assert.deepEqual(refusal(cat, chain(s), {}, 1, id('DELAY')), { kind: 'shared', with: id(s) }, s);
  assert.deepEqual(refusal(cat, chain(s, 'DIGI'), {}, 2, id('PING')), { kind: 'shared', with: id(s) }, s);
}
assert.deepEqual(refusal(cat, chain('SHIMMER', 'ANTDLY'), {}, 2, id('DIGI')), { kind: 'shared', with: id('SHIMMER') }, 'no tail delay beside ANT DELAY');
assert.deepEqual(refusal(cat, chain('SHIMMER'), {}, 1, id('LOFI')), { kind: 'shared', with: id('SHIMMER') }, 'two owners');
assert.equal(refusal(cat, chain('DIGI'), {}, 0, id('LOFI')), null, 'replacing the delay itself is fine');
assert.equal(refusal(cat, chain('DIGI'), {}, 1, id('SPACE')), null);
// ANT DELAY (109) takes the delay memory's free end: beside SHIMMER and the reverbs that leave it, never beside one that fills it, one at a time.
for (const s of ['SHIMMER', 'FREEZE', 'REVERSE', 'LOFI', 'DUCKVERB', 'PITCHDLY']) {
  assert.equal(refusal(cat, chain(s), {}, 1, id('ANTDLY')), null, s);
  assert.equal(refusal(cat, chain('ANTDLY'), {}, 1, id(s)), null, s);
}
for (const s of ['DIGI', 'TAPE', 'VERBITY2', 'CLEARCOAT']) {
  assert.deepEqual(refusal(cat, chain(s), {}, 1, id('ANTDLY')), { kind: 'tail', with: id(s) }, s);
  assert.deepEqual(refusal(cat, chain('ANTDLY'), {}, 1, id(s)), { kind: 'tail', with: id('ANTDLY') }, s);
}
assert.deepEqual(refusal(cat, chain('SHIMMER', 'ANTDLY'), {}, 2, id('ANTDLY')), { kind: 'shared', with: id('ANTDLY') });
assert.equal(refusal(cat, chain('SHIMMER', 'ANTDLY'), {}, 0, id('LOFI')), null, 'swapping the partner keeps ANT DELAY');
// 2026-12-17: the clean amps' code is 1,600 bytes and the lead amps' 3,472 (was 4,440 for all seven): the full chains use a lead amp
assert.equal(refusal({ ...cat, codePool2: undefined }, chain('UK-800', 'IR', 'OBSESS', 'MOUSE'), {}, 4, id('LOFI'))?.kind, 'memory');
assert.equal(refusal(cat, chain('UK-800', 'NAM', 'OCTAVE', 'MOUSE'), {}, 4, id('LOFI'))?.kind, 'memory', 'both pools full');
assert.equal(refusal(cat, chain('US-DLX', 'US-DBL'), {}, 2, id('CHIME')), null, 'the amp heads share their code');
// The second pool (firmware with codePool2): the same chain fits, but an effect never crosses from one pool to the other.
const two = { ...cat, codePool: 10496, codePool2: 7168 };
assert.equal(refusal(two, chain('UK-800', 'IR', 'OBSESS', 'MOUSE'), {}, 4, id('LOFI')), null);
const sized = (pool, pool2, ...sizes) => ({ rooms: [], codePool: pool, codePool2: pool2, effects: Object.fromEntries(sizes.map((n, i) => [i, { code: [i, n] }])) });
assert.equal(refusal(sized(100, 60, 60, 60, 40), [0, 1, E], {}, 2, 2), null, 'an uneven split that fits');
assert.equal(refusal(sized(100, 60, 70, 70), [0, E], {}, 1, 1)?.kind, 'memory', '140 of 160, but neither fits the second pool');
assert.equal(refusal(sized(100, undefined, 60, 60), [0, E], {}, 1, 1)?.kind, 'memory', 'one pool as before');
// 2026-12-20 (ring parts): a tail delay beside an owner runs a bigger copy of its code (ringCode); alone, its own code.
{ const ring = { rooms: [0, 0, 2], codePool: 100, codePool2: undefined, effects: { 0: { code: [0, 40] }, 1: { room: 2, tailDelay: 1, code: [1, 30], ringCode: ['1r', 50] }, 2: { room: 2, tailOwner: 1, code: [2, 20] } } };
  assert.equal(refusal(ring, [0, E, E], {}, 1, 1), null, 'the delay alone: 40 + 30');
  assert.equal(refusal(ring, [0, 1, E], {}, 2, 2)?.kind, 'memory', 'beside the owner: 40 + 50 + 20');
  assert.equal(refusal({ ...ring, codePool: 110 }, [0, 1, E], {}, 2, 2), null, 'exactly 110'); }
assert.equal(refusal(cat, chain('OCTAVE', 'SPACE'), {}, 2, id('CALI'))?.kind, 'dsp');
assert.equal(costText(cat, by('SHIMMER')[1]), '≈15% DSP', 'the same cost at both qualities is said once');
// A catalog without costs (an older effects.json) shows nothing.
assert.equal(roomFor({ effects: {} }, none, {}, 0), null); assert.equal(costText({ effects: {} }, rev), '');
console.log(`${Object.keys(cat.effects).length} effects carry a DSP cost; limit ${percent(cat, limit)}%`);
