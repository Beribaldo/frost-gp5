// Auto-level (web/level_match.js): a cabinet's loudness ignores its file level (the pedal calibrates every IR to the
// same peak) and turns into a CAB block VOL; an AMP model's output is scaled in its output stage to the common level,
// without touching anything else in the record, and a second pass changes nothing.
import assert from 'node:assert/strict';
import fs from 'node:fs/promises';
const root = new URL('../../web/', import.meta.url);
const app = await fs.readFile(new URL('app.js', root), 'utf8');
const version = app.match(/export const VERSION = '([^']+)'/)[1];
const L = await import(new URL(`level_match.js?v=${version}`, root));
const { packRecord, crc32 } = await import(new URL('converter/record.js', root));
const { firwin } = await import(new URL('converter/dsp.js', root));
const { irLoudness, suggestVol, parseFcm, fcmLoudness, levelMatchFcm, IR_TARGET_DB, FCM_TARGET_DB, FCM_MAX_DB, VOL_DEFAULT } = L;
const near = (a, b, tol, msg) => assert.ok(Math.abs(a - b) <= tol, `${msg}: ${a} vs ${b}`);

// Cabinets: a flat response is 0 dB; the file's level does not matter; a darker, narrower cab measures quieter.
const dirac = new Float64Array(512); dirac[0] = 1;
near(irLoudness(dirac), 0, 0.05, 'a flat response');
const cab = Float64Array.from({ length: 512 }, (_, i) => Math.exp(-i / 40) * Math.sin(i * 0.3));
near(irLoudness(cab.map(v => v * 0.01)), irLoudness(cab), 1e-9, 'the file level is calibrated away');
near(irLoudness(cab.map(v => -v)), irLoudness(cab), 1e-9, 'polarity does not change loudness');
assert.ok(irLoudness(cab) < 0, 'a resonant cab is quieter than flat at the same peak');
assert.ok(Number.isFinite(irLoudness(cab)));
// The suggested VOL: at the target it is the default; 6 dB louder halves it (VOL is linear); the range clamps.
assert.deepEqual(suggestVol(IR_TARGET_DB), { vol: VOL_DEFAULT, offsetDb: 0, clamped: false });
assert.equal(suggestVol(IR_TARGET_DB + 6.0206).vol, 40);
assert.equal(suggestVol(IR_TARGET_DB - 1.9382).vol, 100);
assert.deepEqual(suggestVol(IR_TARGET_DB - 20), { vol: 100, offsetDb: -20, clamped: true });
assert.equal(suggestVol(IR_TARGET_DB + 60).vol, 1, 'never 0, which would mute the block');
assert.equal(suggestVol(IR_TARGET_DB + 60).clamped, true);

// AMP models: a small converted-style model, too loud for the target.
const aa = Array.from(firwin(20, 0.45));
const model = { pre: [[1, 0, 0, 1, 0, 0]], mid: [[1, 0.2, 0, 1, -0.5, 0.1]], post: [[0.05, 0.05, 0, 1, -0.8, 0]], g: 3,
  A: [[0.8, 0.7], [0.9, 0.9]], K: [[2, 2], [1.5, 1.5]], ea: 0.001, ek: [0.1, 0.1], aa };
const rec = packRecord('TEST AMP', model), before = fcmLoudness(parseFcm(rec).model);
assert.equal(parseFcm(rec).name, 'TEST AMP');
assert.ok(Math.abs(before - FCM_TARGET_DB) > 1, 'the test model starts away from the target');
const out = levelMatchFcm(rec);
assert.equal(out.applied, true);
near(out.afterDb, FCM_TARGET_DB, 0.01, 'the model plays at the target');
near(out.gainDb, FCM_TARGET_DB - before, 1e-9, 'gain is the distance to the target');
assert.equal(out.record.length, rec.length);
const dv = new DataView(out.record.buffer, out.record.byteOffset, out.record.length);
assert.equal(dv.getUint32(out.record.length - 4, true), crc32(out.record.subarray(0, out.record.length - 4)), 'the checksum is updated');
// Only the output stage's numerator changes: the name, section counts, input and middle filters, the nonlinearity
// and the anti-alias filter stay byte for byte.
const p = parseFcm(out.record).model, g = 10 ** (out.gainDb / 20);
assert.deepEqual(p.pre, parseFcm(rec).model.pre); assert.deepEqual(p.mid, parseFcm(rec).model.mid);
for (const k of ['g', 'A', 'K', 'ea', 'ek', 'aa']) assert.deepEqual(p[k], parseFcm(rec).model[k], `${k} unchanged`);
const f32 = v => Math.fround(v);
assert.deepEqual(p.post[0].slice(3), parseFcm(rec).model.post[0].slice(3), 'the output filter poles are unchanged');
for (let i = 0; i < 3; i++) near(p.post[0][i], f32(parseFcm(rec).model.post[0][i] * g), 1e-7, `output stage b${i} scaled`);
assert.deepEqual(Array.from(out.record.subarray(0, 16)), Array.from(rec.subarray(0, 16)), 'the name is unchanged');
// A second pass is a no-op, and the original record is never modified.
const again = levelMatchFcm(out.record);
assert.equal(again.applied, false); assert.equal(again.record, out.record);
assert.deepEqual(Array.from(packRecord('TEST AMP', model)), Array.from(rec), 'the input record is left alone');
// A model with no output filter gets a plain gain section, and still lands on the target.
const bare = packRecord('BARE', { ...model, post: [] }), bareOut = levelMatchFcm(bare);
assert.equal(bareOut.applied, true); near(bareOut.afterDb, FCM_TARGET_DB, 0.01, 'a model without an output filter');
assert.equal(parseFcm(bareOut.record).model.post.length, 1);
// A model that would need more than FCM_MAX_DB is left as it is (an unusual capture is not forced).
const quiet = packRecord('QUIET', { ...model, post: [[0.05 * 10 ** (-(FCM_MAX_DB + 25) / 20), 0, 0, 1, -0.8, 0]] }), q = levelMatchFcm(quiet);
assert.equal(q.applied, false); assert.equal(q.record, quiet);
// A damaged record is refused, not leveled.
const bad = Uint8Array.from(rec); bad[100] ^= 1;
assert.throws(() => levelMatchFcm(bad));
for (const v of [out.gainDb, out.beforeDb, out.afterDb]) assert.ok(Number.isFinite(v));
console.log('level_match ok');
