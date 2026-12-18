// DI riff player (web/di_player.js): the loop region stays inside the file and never collapses, the position folds into
// the loop, and the player starts, pauses, resumes and stops its looping source where it should, at the set volume
// and output.
import assert from 'node:assert/strict';
import fs from 'node:fs/promises';
const root = new URL('../../web/', import.meta.url);
const app = await fs.readFile(new URL('app.js', root), 'utf8');
const version = app.match(/export const VERSION = '([^']+)'/)[1];
const { loopRegion, loopPosition, clock, DiPlayer, MIN_LOOP } = await import(new URL(`di_player.js?v=${version}`, root));
const near = (a, b, msg) => assert.ok(Math.abs(a - b) < 1e-9, `${msg}: ${a} vs ${b}`);

assert.deepEqual(loopRegion(10, 2, 4), { start: 2, end: 4 });
assert.deepEqual(loopRegion(10, -1, 12), { start: 0, end: 10 }, 'clamped to the file');
assert.deepEqual(loopRegion(10, 3, 0), { start: 3, end: 10 }, 'no end: to the end of the file');
assert.deepEqual(loopRegion(10, 5, 5), { start: 5, end: 5 + MIN_LOOP }, 'never empty');
assert.deepEqual(loopRegion(10, 10, 10), { start: 10 - MIN_LOOP, end: 10 }, 'a start at the end moves back');
assert.deepEqual(loopRegion(10, 'x', NaN), { start: 0, end: 10 });
assert.deepEqual(loopRegion(0.01, 0, 1), { start: 0, end: 0.01 });
near(loopPosition({ start: 2, end: 4 }, 2, 0.5), 2.5, 'inside the first pass');
near(loopPosition({ start: 2, end: 4 }, 2, 5.25), 3.25, 'folded after two loops');
near(loopPosition({ start: 2, end: 4 }, 3, 1.5), 2.5, 'resumed mid-loop, wraps to the start');
assert.equal(clock(65.5), '1:05.50');

// A fake Web Audio context.
const made = [];
class Ctx {
  constructor(opt) { this.opt = opt; this.currentTime = 0; this.destination = {}; this.sink = ''; made.push(this); this.sources = []; }
  createGain() { return { gain: { value: 1 }, connect: to => { this.gainTo = to; } }; }
  createBufferSource() { const s = { started: null, stopped: false, connect: to => { s.to = to; }, start: (when, off) => { s.started = off; }, stop: () => { s.stopped = true; }, disconnect() {} }; this.sources.push(s); return s; }
  async decodeAudioData(ab) { if (!(ab instanceof ArrayBuffer) || ab.byteLength === 0) throw new Error('bad'); return { duration: ab.byteLength / 100 }; }
  async setSinkId(id) { this.sink = id; }
  resume() {}
}
const p = new DiPlayer({ AudioContextClass: Ctx });
assert.equal(p.play(), false, 'nothing to play before a file');
assert.equal(await p.load(new Uint8Array(800)), 8);
const c = made[0];
assert.equal(c.opt.latencyHint, 'interactive');
assert.equal(c.gainTo, c.destination);
assert.deepEqual(p.region, { start: 0, end: 8 });
p.setRegion(2, 5);
assert.ok(p.play()); const s1 = c.sources[0];
assert.equal(s1.loop, true); assert.equal(s1.loopStart, 2); assert.equal(s1.loopEnd, 5); assert.equal(s1.started, 2, 'starts at the loop start');
assert.equal(s1.to, p.gain);
c.currentTime = 4.5;   // 4.5 s later: 2 + 4.5 = 6.5 -> 3.5 in a 3 s loop from 2
near(p.position(), 3.5, 'position after one wrap');
p.pause(); assert.equal(s1.stopped, true); assert.equal(p.playing, false); near(p.offset, 3.5, 'paused where it was');
p.play(); assert.equal(c.sources[1].started, 3.5, 'resumes where it paused');
c.currentTime = 5;
p.setRegion(6, 7); const s3 = c.sources.at(-1);
assert.equal(p.playing, true, 'a new region keeps playing'); assert.equal(s3.loopStart, 6); assert.equal(s3.started, 6, 'outside the new region: from its start');
p.stop(); assert.equal(p.playing, false); assert.equal(p.offset, 6);
p.setGain(2); assert.equal(p.gain.gain.value, 1); p.setGain(0.3); assert.equal(p.gain.gain.value, 0.3);
assert.equal(await p.setSink('usb-gp5'), true); assert.equal(c.sink, 'usb-gp5');
class NoSink extends Ctx {} NoSink.prototype.setSinkId = undefined;
const q = new DiPlayer({ AudioContextClass: NoSink });
assert.equal(await q.setSink('x'), false, 'no output choice in this browser');
await assert.rejects(q.load(new Uint8Array(0)));
// Loading a new file stops the old one.
p.play(); const last = c.sources.at(-1); await p.load(new Uint8Array(300));
assert.equal(last.stopped, true); assert.deepEqual(p.region, { start: 0, end: 3 });
console.log('di_player ok');
