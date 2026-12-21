// The Live board's level meters (web/level_meter.js): the windowed DSP meter reads (version 2 of 0x7f36 /
// 0x7f35, firmware/dsp/firmware.h frost_meter_read) through the platform's DSP bridge (7E 03 stage, 7E 04 send).
import assert from 'node:assert/strict';
import { INPUT, OUTPUT, meterRequest, decodeMeter, readMeter, toDb, dbText, fill, LevelMeters } from '../../web/level_meter.js';

const le32 = x => [x & 255, (x >>> 8) & 255, (x >>> 16) & 255, (x >>> 24) & 255];
const f32 = x => { const b = new Uint8Array(4); new DataView(b.buffer).setFloat32(0, x, true); return [...b]; };
/** A DSP reply as frost_meter_read writes it: cmd, 48, version, token, status, then the meter's words. */
function reply(cmd, token, { version = 2, status = 0, peak = 0 } = {}) {
  const words = Array(8).fill(0);
  if (!status) { words[0] = 64; if (cmd === INPUT) words[3] = peak; }
  const out = [cmd & 255, cmd >> 8, 48, 0, ...le32(version), ...le32(token), ...le32(status), ...words.flatMap(le32)];
  if (cmd === OUTPUT && !status) out.splice(20, 4, ...f32(peak));
  return out;
}

// The request: command, 12 bytes, version 2, the token.
assert.deepEqual(meterRequest(INPUT, 0x01020304), [0x36, 0x7f, 12, 0, 2, 0, 0, 0, 4, 3, 2, 1]);
assert.deepEqual(meterRequest(OUTPUT, 7).slice(0, 4), [0x35, 0x7f, 12, 0]);

// Decoding: the input's Q31 peak and the output's float peak, both with full scale = 1.
assert.deepEqual(decodeMeter(INPUT, reply(INPUT, 5, { peak: 0x40000000 }), 5), { peak: 0.5 });
assert.deepEqual(decodeMeter(INPUT, reply(INPUT, 5, { peak: 0x80000000 }), 5), { peak: 1 });
assert.deepEqual(decodeMeter(OUTPUT, reply(OUTPUT, 6, { peak: 0.25 }), 6), { peak: 0.25 });
assert.deepEqual(decodeMeter(OUTPUT, reply(OUTPUT, 6, { peak: 2 }), 6), { peak: 2 }, 'the output can pass full scale');
// An older firmware refuses version 2 ("bad version"): the meters say so instead of guessing.
assert.deepEqual(decodeMeter(INPUT, reply(INPUT, 5, { version: 1, status: 3 }), 5), { old: true });
// Anything else is no reading: another token or command, a short reply, a version-1 answer, a bad float.
assert.equal(decodeMeter(INPUT, reply(INPUT, 4, { peak: 1 }), 5), null);
assert.equal(decodeMeter(OUTPUT, reply(INPUT, 5, { peak: 1 }), 5), null);
assert.equal(decodeMeter(INPUT, reply(INPUT, 5).slice(0, 47), 5), null);
assert.equal(decodeMeter(INPUT, reply(INPUT, 5, { version: 1 }), 5), null);
assert.equal(decodeMeter(OUTPUT, reply(OUTPUT, 5, { peak: NaN }), 5), null);
assert.equal(decodeMeter(OUTPUT, reply(OUTPUT, 5, { peak: 17 }), 5), null);

// dB and the bar.
assert.equal(toDb(1), 0); assert.equal(Math.round(toDb(0.5)), -6); assert.equal(toDb(0), -Infinity);
assert.equal(dbText(-18.4), '-18 dB'); assert.equal(dbText(-Infinity), '-∞'); assert.equal(dbText(2.2), '+2 dB');
assert.equal(fill(0), 1); assert.equal(fill(-60), 0); assert.equal(fill(-30), 0.5); assert.equal(fill(6), 1);

// The bridge: 7E 03 stages the 12 bytes at offset 0, 7E 04 sends them and returns status, length, the DSP's reply.
function bridge(dsp) {
  const log = []; let staged = null;
  const ask = async p => {
    log.push(p.slice(0, 2).join());
    if (p[1] === 0x03) { staged = p.slice(4); return Uint8Array.from([0x7e, 0x03, p[2] === 0 && p[3] === 0 ? 1 : 0]); }
    if (p[1] === 0x04) {
      assert.deepEqual(p, [0x7e, 0x04, 12, 0, 30]);
      const cmd = staged[0] | (staged[1] << 8), token = staged[8] | (staged[9] << 8) | (staged[10] << 16) | (staged[11] * 2 ** 24);
      const r = dsp(cmd, token, staged); return r ? Uint8Array.from([0x7e, 0x04, 0x14, r.length, ...r]) : null;
    }
    return null;
  };
  return { ask, log };
}
{
  const { ask, log } = bridge((cmd, token) => reply(cmd, token, { peak: cmd === INPUT ? 0x20000000 : 0.5 }));
  assert.deepEqual(await readMeter(ask, INPUT, 9), { peak: 0.25 });
  assert.deepEqual(await readMeter(ask, OUTPUT, 10), { peak: 0.5 });
  assert.deepEqual(log, ['126,3', '126,4', '126,3', '126,4']);
}
assert.equal(await readMeter(bridge(() => null).ask, INPUT, 1), null, 'no DSP answer');
assert.equal(await readMeter(async () => null, INPUT, 1), null, 'no pedal answer');

// The meters: polling only while ready(), "n/a" and no more reads on an old firmware, ballistics.
class Node {
  constructor() { this.children = []; this.style = {}; this.hidden = false; this.textContent = ''; this.title = ''; this.className = ''; const set = new Set(); this.classList = { toggle: (c, on) => { on ? set.add(c) : set.delete(c); }, remove: (...c) => c.forEach(x => set.delete(x)), contains: c => set.has(c) }; }
  append(...n) { this.children.push(...n); }
}
globalThis.document = { createElement: () => new Node() };
const tick = () => new Promise(r => setImmediate(r));
{
  let t = 0, reads = 0, ready = false;
  const { ask } = bridge((cmd, token) => { reads++; return reply(cmd, token, { peak: cmd === INPUT ? 0x80000000 : 0.125 }); });
  const host = new Node(), m = new LevelMeters(host, { now: () => t, wait: () => tick() });
  assert.equal(host.children.length, 2);
  m.start(ask, () => ready);
  for (let i = 0; i < 5; i++) await tick();
  assert.equal(reads, 0, 'nothing is read while a transfer runs');
  ready = true; for (let i = 0; i < 12; i++) await tick();
  assert.ok(reads >= 2);
  const [inp, out] = host.children;
  assert.equal(inp.children[2].textContent, '0 dB'); assert.ok(inp.classList.contains('clip'));
  assert.equal(out.children[2].textContent, '-18 dB'); assert.ok(!out.classList.contains('clip'));
  m.stop(); const after = reads; for (let i = 0; i < 6; i++) await tick();
  assert.equal(reads, after, 'stop() ends the polling'); assert.equal(host.hidden, true);
  // Ballistics: a quieter reading lets the bar fall 24 dB a second; the peak tick holds 1.5 s.
  const l = m.lanes[INPUT]; t = 10000; m.show(INPUT, 1); t = 10500; m.show(INPUT, 0.001);
  assert.equal(Math.round(l.db), -12); assert.equal(l.peak, 0);
  t = 11600; m.show(INPUT, 0.001); assert.equal(Math.round(l.peak), -60);
}
{
  let reads = 0;
  const { ask } = bridge((cmd, token) => { reads++; return reply(cmd, token, { version: 1, status: 3 }); });
  const host = new Node(), m = new LevelMeters(host, { wait: () => tick() });
  m.start(ask); for (let i = 0; i < 12; i++) await tick();
  assert.equal(reads, 1, 'an old firmware is asked once');
  assert.equal(host.children[0].children[2].textContent, 'n/a');
  assert.match(host.children[1].title, /newer Frost firmware/);
}
console.log('level meters ok');
