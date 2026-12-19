// Blend two IRs (web/ir_blend.js): each file is resampled and trimmed to the same length, the mix control is an
// equal-power crossfade of the two at equal energy, B's polarity and alignment delay act as set, and what comes out
// is finite, not clipped, and converts to a cabinet record like any uploaded .wav.
import assert from 'node:assert/strict';
import fs from 'node:fs/promises';
const root = new URL('../../web/', import.meta.url);
const app = await fs.readFile(new URL('app.js', root), 'utf8');
const version = app.match(/export const VERSION = '([^']+)'/)[1];
const B = await import(new URL(`ir_blend.js?v=${version}`, root));
const { convertIr, readWav } = await import(new URL(`ir.js?v=${version}`, root));
const { prepareIr, blendIrs, bestLag, delaySamples, shape, floatWav, unitEnergy, energy, RATE, BLEND_LENGTH } = B;

const near = (a, b, tol, msg) => assert.ok(Math.abs(a - b) <= tol, `${msg}: ${a} vs ${b}`);
const ir = (n, decay, f, phase = 0) => Float64Array.from({ length: n }, (_, i) => Math.exp(-i / decay) * Math.sin(i * f + phase));
const finite = y => { for (const v of y) assert.ok(Number.isFinite(v), 'every sample is finite'); };

// Resample and length: a 48 kHz file with 4 silent samples comes back at 44.1 kHz, its onset at sample 2, BLEND_LENGTH long.
const src = new Float64Array(3000); src.set(ir(2996, 120, 0.21), 4);
const p48 = prepareIr(floatWav(src, 48000));
assert.equal(p48.sourceRate, 48000);
assert.equal(p48.h.length, BLEND_LENGTH);
assert.equal(BLEND_LENGTH, 512 + Math.ceil(20 * RATE / 1000));
let first = p48.h.findIndex(v => Math.abs(v) >= 0.1 * Math.max(...p48.h.map(Math.abs)));
assert.equal(first, 2, 'onset trimmed to sample 2, as convertIr trims it');
const short = prepareIr(floatWav(ir(100, 10, 0.5), 44100));
assert.equal(short.h.length, BLEND_LENGTH, 'a short IR is padded to the same length');
assert.ok(short.h.slice(200).every(v => v === 0), 'padding is silence');
assert.throws(() => prepareIr(floatWav(new Float64Array(600), 44100)), /silent/);

// Mix 0 / 50 / 100 with no delay or shaping: only A, the equal-power sum, only B (each at unit energy).
const a = ir(BLEND_LENGTH, 60, 0.3), b = ir(BLEND_LENGTH, 90, 0.11, 1);
const ua = unitEnergy(a), ub = unitEnergy(b);
const y0 = blendIrs(a, b, { mix: 0 }), y100 = blendIrs(a, b, { mix: 100 }), y50 = blendIrs(a, b, { mix: 50 });
for (let i = 0; i < BLEND_LENGTH; i++) {
  near(y0[i], ua[i], 1e-12, `mix 0 is A at ${i}`);
  near(y100[i], ub[i], 1e-12, `mix 100 is B at ${i}`);
  near(y50[i], Math.SQRT1_2 * (ua[i] + ub[i]), 1e-12, `mix 50 is the equal-power sum at ${i}`);
}
// The level does not jump with the mix: two unrelated IRs keep about the energy of one all the way across.
const uncorrelated = Float64Array.from({ length: BLEND_LENGTH }, (_, i) => Math.exp(-i / 70) * Math.sin(i * 1.7) * Math.cos(i * 0.37));
for (const mix of [0, 25, 50, 75, 100]) near(energy(blendIrs(a, uncorrelated, { mix })), 1, 0.25, `energy at mix ${mix}`);

// Polarity: inverting B subtracts it, and the same IR against itself inverted cancels (an error, not silence).
const inv = blendIrs(a, b, { mix: 50, invertB: true });
for (let i = 0; i < BLEND_LENGTH; i++) near(inv[i], Math.SQRT1_2 * (ua[i] - ub[i]), 1e-12, `inverted B at ${i}`);
assert.throws(() => blendIrs(a, a, { mix: 50, invertB: true }), /cancel/);
near(energy(blendIrs(a, a, { mix: 50 })), 2, 1e-9, 'the same IR twice in phase adds up (+3 dB at equal power)');

// Sample shifts: whole samples move the IR exactly; half a sample lands between two (a slow sine stays a sine).
const x = ir(400, 30, 0.2), d5 = delaySamples(x, 5);
for (let i = 0; i < 395; i++) near(d5[i + 5], x[i], 1e-12, `5-sample shift at ${i}`);
for (let i = 0; i < 5; i++) assert.equal(d5[i], 0);
const slow = Float64Array.from({ length: 400 }, (_, i) => Math.sin(i * 0.05)), half = delaySamples(slow, 0.5);
for (let i = 100; i < 300; i++) near(half[i], Math.sin((i - 0.5) * 0.05), 2e-3, `half-sample shift at ${i}`);
// The delay control: positive delays B, negative delays A, by delayMs * 44.1 samples.
const k = 10, ms = k * 1000 / RATE;
const dB = blendIrs(a, b, { mix: 100, delayMs: ms }), dA = blendIrs(a, b, { mix: 0, delayMs: -ms });
for (let i = 40; i < 400; i++) { near(dB[i + k], ub[i], 1e-6, `B delayed ${k} samples at ${i}`); near(dA[i + k], ua[i], 1e-6, `A delayed ${k} samples at ${i}`); }
assert.throws(() => blendIrs(a, b, { delayMs: 25 }), /20 ms/);

// Auto-align finds how much later B is, and a flipped B.
const later = new Float64Array(BLEND_LENGTH); later.set(a.subarray(0, BLEND_LENGTH - 7).map(v => -v), 7);
assert.deepEqual((({ lag, inverted }) => ({ lag, inverted }))(bestLag(a, later)), { lag: 7, inverted: true });
const aligned = blendIrs(a, later, { mix: 50, invertB: true, delayMs: -7 * 1000 / RATE });
near(energy(aligned.subarray(20, 480)), 2 * energy(ua.subarray(13, 473)), 1e-6, 'aligned and re-inverted, the two add in phase');
assert.equal(bestLag(a, a).lag, 0);

// Low and high cut: a high-pass removes DC, a low-pass removes the top; 0 is off.
const hp = shape(new Float64Array(BLEND_LENGTH).fill(1), 'highpass', 200);
assert.ok(Math.abs(hp[BLEND_LENGTH - 1]) < 0.01, 'high-pass settles to zero on DC');
const nyq = Float64Array.from({ length: BLEND_LENGTH }, (_, i) => (i % 2 ? -1 : 1)), lp = shape(nyq, 'lowpass', 2000);
assert.ok(Math.max(...lp.slice(200).map(Math.abs)) < 1e-3, 'low-pass stops the top octave');
assert.deepEqual(Array.from(shape(nyq, 'lowpass', 0)), Array.from(nyq), 'low-pass at 0 is off');
assert.deepEqual(Array.from(shape(nyq, 'highpass', 0)), Array.from(nyq), 'high-pass at 0 is off');

// Every setting gives finite samples; the WAV never clips and converts to a pedal record.
for (const mix of [0, 33, 50, 80, 100]) for (const invertB of [false, true]) for (const delayMs of [-20, -1.234, 0, 0.5, 20])
  for (const [highpassHz, lowpassHz] of [[0, 0], [80, 8000], [1000, 2000]]) {
    const y = blendIrs(a, b, { mix, invertB, delayMs, highpassHz, lowpassHz }); finite(y);
    assert.equal(y.length, BLEND_LENGTH);
  }
const loud = Float64Array.from(y50, v => v * 40), wav = floatWav(loud);
const back = readWav(wav);
assert.equal(back.rate, RATE);
assert.ok(Math.max(...back.x.map(Math.abs)) <= 1, 'the WAV is scaled under full scale, never clipped');
const cab = convertIr(floatWav(y50), 'BLEND');
assert.equal(cab.record.length, 1048);
assert.equal(cab.h.length, 512);
finite(cab.h);
console.log('ir_blend ok');
