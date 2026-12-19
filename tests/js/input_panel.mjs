// The chain's INPUT panel: GLOBAL SETTINGS -> AUDIO -> INSTRUMENT read from glb-0 byte 31 and set with CC 45 on
// channel 16, confirmed from the record; a firmware that ignores CC 45 is told apart and the choice is turned off.
import assert from 'node:assert/strict';
import fs from 'node:fs/promises';
const root = new URL('../../web/', import.meta.url);
const app = await fs.readFile(new URL('app.js', root), 'utf8');
const version = app.match(/export const VERSION = '([^']+)'/)[1];
const P = await import(new URL(`input_panel.js?v=${version}`, root));

const rec = b => { const g = new Uint8Array(64); g[0] = 0x46; g[1] = 0x47; g[31] = b; return g; };
assert.equal(P.instrumentOf(rec(0)), null, 'a record from before INSTRUMENT says nothing');
assert.equal(P.instrumentOf(rec(1)), 'gtr'); assert.equal(P.instrumentOf(rec(2)), 'bass');
assert.equal(P.instrumentOf(rec(3)), null); assert.equal(P.instrumentOf(null), null);
assert.deepEqual(P.instrumentMessage(true), [0xbf, 45, 127]); assert.deepEqual(P.instrumentMessage(false), [0xbf, 45, 0]);

// A firmware with INSTRUMENT: the CC changes the setting and the record follows after the save delay.
const pedal = (supports, byte = 1) => ({ byte, sent: [], send(m) { this.sent.push(m); if (supports && m[1] === 45) this.byte = m[2] >= 64 ? 2 : 1; }, async read() { return rec(this.byte); } });
const nowait = async () => {};
let p = pedal(true);
assert.equal(await P.setInstrument(true, { send: m => p.send(m), read: () => p.read(), wait: nowait }), 'saved');
assert.deepEqual(p.sent, [[0xbf, 45, 127]]);
assert.equal(await P.setInstrument(false, { send: m => p.send(m), read: () => p.read(), wait: nowait }), 'saved');
// The current beta firmware ignores CC 45: told apart, nothing else sent.
p = pedal(false, 0);
assert.equal(await P.setInstrument(true, { send: m => p.send(m), read: () => p.read(), wait: nowait }), 'unsupported');
assert.equal(p.sent.length, 1);
// Issue #69: a record from before INSTRUMENT. GTR, already the choice, may not be saved (firmware before the fix):
// that is not 'unsupported', and BASS then works on the same connection. A firmware without INSTRUMENT still says no to BASS.
const lazy = { byte: 0, sent: [], send(m) { this.sent.push(m); const b = m[2] >= 64 ? 2 : 1; if (b === 2 || this.byte) this.byte = b; }, async read() { return rec(this.byte); } };
assert.equal(await P.setInstrument(false, { send: m => lazy.send(m), read: () => lazy.read(), wait: nowait }), 'default');
assert.equal(await P.setInstrument(true, { send: m => lazy.send(m), read: () => lazy.read(), wait: nowait }), 'saved');
p = pedal(false, 0);
assert.equal(await P.setInstrument(false, { send: m => p.send(m), read: () => p.read(), wait: nowait }), 'default');
assert.equal(await P.setInstrument(true, { send: m => p.send(m), read: () => p.read(), wait: nowait }), 'unsupported');
// A pedal that goes away.
assert.equal(await P.setInstrument(true, { send: () => { throw new Error('gone'); }, read: async () => rec(1), wait: nowait }), 'failed');
assert.equal(await P.setInstrument(true, { send() {}, read: async () => null, wait: nowait }), 'failed');
// The page: the INPUT end is a button that opens the panel.
const html = await fs.readFile(new URL('index.html', root), 'utf8');
assert.match(html, /class="chainend chainin" id="chain-in" role="button" tabindex="0"/);
assert.match(app, /openInputPanel\(inputHooks\)/);
console.log(`Version ${version}: input panel checks passed`);
