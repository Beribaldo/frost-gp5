// Input and output level meters on the Live board: the DSP's own peak meters (firmware/dsp/firmware.h
// frost_meter_read), read through the platform's DSP bridge (7E 03 stages a DSP frame, 7E 04 sends it and
// returns the DSP's reply). Version 2 of the input (0x7f36) and output (0x7f35) reads gives the peak since the
// previous version-2 read, so each poll shows the loudest moment since the last one. A firmware without it
// answers "bad version": the meters then say so and stop asking. Read-only: nothing is written to the pedal.
// Each read is one DSP command (like one step of the VOL knob), a few per second at most and only over USB.
export const INPUT = 0x7f36, OUTPUT = 0x7f35;
const BAD_VERSION = 3, FLOOR = -60;
const le32 = x => [x & 255, (x >>> 8) & 255, (x >>> 16) & 255, (x >>> 24) & 255];
const u32 = (b, o) => (b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)) >>> 0;

/** The 12-byte DSP request: command, length 12, version 2, token. */
export const meterRequest = (cmd, token) => [cmd & 255, cmd >> 8, 12, 0, ...le32(2), ...le32(token)];
/**
 * A 48-byte DSP reply as { peak } with full scale = 1 (the output can pass it: the chain's float runs to 16),
 * { old: true } for a firmware without windowed reads, or null for anything else (lost, mismatched, refused).
 */
export function decodeMeter(cmd, data, token) {
  if (!data || data.length !== 48 || (data[0] | (data[1] << 8)) !== cmd || data[2] !== 48 || data[3] || u32(data, 8) !== token) return null;
  const version = u32(data, 4), status = u32(data, 12);
  if (status === BAD_VERSION) return { old: true };
  if (status || version !== 2) return null;
  if (cmd === INPUT) return { peak: u32(data, 28) / 2147483648 };   // absolute Q31 peak (INT32_MIN = 2^31)
  const f = new DataView(Uint8Array.from(data.slice(20, 24)).buffer).getFloat32(0, true);
  return Number.isFinite(f) && f >= 0 && f <= 16 ? { peak: f } : null;
}
/** dBFS of a linear peak, -Infinity for silence. */
export const toDb = peak => peak > 0 ? 20 * Math.log10(peak) : -Infinity;
/** "-18 dB", "-∞" under the floor, "+2 dB" over full scale. */
export const dbText = db => db <= FLOOR ? '-∞' : `${db > 0 ? '+' : ''}${Math.round(db)} dB`;
/** Bar fill 0..1 over FLOOR..0 dBFS. */
export const fill = db => Math.max(0, Math.min(1, (db - FLOOR) / -FLOOR));

/** One windowed read through the bridge: { peak }, { old: true } or null. ask = MidiPedal.ask. */
export async function readMeter(ask, cmd, token) {
  const staged = await ask([0x7e, 0x03, 0, 0, ...meterRequest(cmd, token)]);
  if (!staged || staged[1] !== 0x03 || staged[2] !== 1) return null;
  const r = await ask([0x7e, 0x04, 12, 0, 30]);   // send 12 bytes, wait up to 300 ms for the DSP
  if (!r || r[1] !== 0x04 || r.length < 4 || r.length < 4 + r[3]) return null;
  return decodeMeter(cmd, r.slice(4, 4 + r[3]), token);
}

/**
 * The two meters in the board's title line. start(ask, ready) polls while ready() is true (no transfer
 * running, page visible); stop() ends it. Peaks hold 1.5 s, the bar falls 24 dB a second (PPM-like).
 */
export class LevelMeters {
  constructor(host, { interval = 250, now = () => performance.now(), wait = ms => new Promise(r => setTimeout(r, ms)) } = {}) {
    this.host = host; this.interval = interval; this.now = now; this.wait = wait; this.run = 0; this.token = 1;
    this.lanes = {};
    if (host) {
      host.textContent = '';
      for (const [cmd, name] of [[INPUT, 'In'], [OUTPUT, 'Out']]) {
        const box = document.createElement('div'), label = document.createElement('span'), bar = document.createElement('span'), level = document.createElement('i'), hold = document.createElement('b'), value = document.createElement('span');
        box.className = 'lvlmeter'; label.className = 'lvlname'; bar.className = 'lvlbar'; value.className = 'lvlvalue';
        label.textContent = name; value.textContent = '—'; bar.append(level, hold); box.append(label, bar, value);
        box.title = cmd === INPUT ? 'Input level: the guitar at the GP-5 input, peak in dB below full scale' : 'Output level: what reaches the GP-5 outputs, after VOL, peak in dB below full scale; red at full scale, where the output clips';
        host.append(box);
        this.lanes[cmd] = { box, level, hold, value, db: -Infinity, peak: -Infinity, peakAt: 0, at: 0 };
      }
    }
  }
  /** Show one reading: the bar falls slowly from a louder one, the peak tick holds. */
  show(cmd, peak) {
    const l = this.lanes[cmd]; if (!l) return;
    const t = this.now(), db = toDb(peak), fallen = l.db - 24 * (t - l.at) / 1000;
    l.db = Math.max(db, fallen); l.at = t;
    if (db >= l.peak || t - l.peakAt > 1500) { l.peak = db; l.peakAt = t; }
    l.level.style.width = `${(fill(l.db) * 100).toFixed(1)}%`;
    l.hold.style.left = `${(fill(l.peak) * 100).toFixed(1)}%`;
    l.hold.hidden = l.peak <= FLOOR;
    l.value.textContent = dbText(l.peak);
    l.box.classList.toggle('clip', l.peak >= 0);
    l.box.classList.toggle('hot', l.peak >= -6 && l.peak < 0);
  }
  /** No reading: dashes (the pedal did not answer) or the firmware's own limit. */
  blank(text, why) {
    for (const l of Object.values(this.lanes)) {
      l.db = l.peak = -Infinity; l.level.style.width = '0%'; l.hold.hidden = true; l.value.textContent = text;
      l.box.classList.remove('clip', 'hot'); if (why) l.box.title = why;
    }
  }
  start(ask, ready = () => true) {
    const run = ++this.run;
    if (this.host) this.host.hidden = false;
    (async () => {
      let misses = 0;
      while (run === this.run) {
        if (ready()) {
          let old = false, any = false;
          for (const cmd of [INPUT, OUTPUT]) {
            if (run !== this.run || !ready()) break;
            this.token = this.token % 0xfffffff0 + 1;
            let r = null; const read = this.inflight = readMeter(ask, cmd, this.token).catch(() => null);
            try { r = await read; } finally { if (this.inflight === read) this.inflight = null; }
            if (run !== this.run) return;
            if (r?.old) { old = true; break; }
            if (r) { any = true; this.show(cmd, r.peak); }
          }
          if (old) { this.blank('n/a', 'Level meters need a newer Frost firmware (windowed input and output peaks).'); return; }
          misses = any ? 0 : misses + 1;
          if (misses === 3) this.blank('—');
        }
        await this.wait(this.interval);
      }
    })();
  }
  /** Settles when a read already in flight is over (before a transfer that must not overlap it). */
  settle() { return this.inflight || Promise.resolve(); }
  stop() { this.run++; this.blank('—'); if (this.host) this.host.hidden = true; }
}
