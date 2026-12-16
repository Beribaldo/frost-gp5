// Drum patterns (web/drum_patterns.js): every pattern fits its grid, renders to a loop of exactly its bars at its
// tempo without clipping, and becomes a WAV the Drums page can keep.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
const version = readFileSync(new URL('../../web/app.js', import.meta.url), 'utf8').match(/export const VERSION = '([^']+)'/)[1];
const { DRUM_PATTERNS, stepsPerBar, renderPattern, wavBytes } = await import(`../../web/drum_patterns.js?v=${version}`);
const PIECES = 9;
assert.ok(DRUM_PATTERNS.length >= 20);
assert.equal(new Set(DRUM_PATTERNS.map(p => p.name)).size, DRUM_PATTERNS.length, 'names are unique (the Drums page keys loops by name)');
for (const p of DRUM_PATTERNS) {
  assert.ok(['4/4', '3/4'].includes(p.sig), p.name);
  assert.ok(p.bpm >= 40 && p.bpm <= 240 && p.bars >= 1 && p.bars <= 4 && p.swing >= 0.5 && p.swing <= 0.75, p.name);
  assert.ok(p.rows.length <= PIECES && p.rows.some(r => r.includes('x')), p.name);
  const steps = stepsPerBar(p) * p.bars;
  for (const r of p.rows) {
    assert.match(r, /^[x.]*$/, p.name);
    if (r) assert.equal(steps % r.length, 0, `${p.name}: a row repeats evenly across the pattern`);
  }
  const rate = 48000, [L, R] = renderPattern(p, rate), beats = (p.sig === '3/4' ? 3 : 4) * p.bars;
  assert.ok(Math.abs(L.length - rate * 60 / p.bpm * beats) <= 1, `${p.name}: length is its bars at its tempo`);
  assert.equal(R.length, L.length);
  let peak = 0; for (const x of L) peak = Math.max(peak, Math.abs(x));
  assert.ok(peak > 0.05 && peak <= 0.9 + 1e-6, `${p.name}: audible and not clipped (${peak})`);
  const wav = new DataView(wavBytes([L, R], rate));
  assert.equal(String.fromCharCode(...new Uint8Array(wav.buffer, 0, 4)), 'RIFF');
  assert.equal(wav.getUint32(24, true), rate); assert.equal(wav.getUint16(22, true), 2); assert.equal(wav.getUint32(40, true), L.length * 4);
}
console.log('drum patterns ok:', DRUM_PATTERNS.length);
