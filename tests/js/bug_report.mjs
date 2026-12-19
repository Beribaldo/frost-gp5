// Report a bug: the facts it adds (versions, connection, browser and system) and the pre-filled GitHub issue.
// It must carry no preset names and read nothing from the pedal but its firmware version.
import assert from 'node:assert/strict';
import fs from 'node:fs/promises';
const root = new URL('../../web/', import.meta.url);
const app = await fs.readFile(new URL('app.js', root), 'utf8');
const version = app.match(/export const VERSION = '([^']+)'/)[1];
const B = await import(new URL(`bug_report.js?v=${version}`, root));

const UA = {
  chromeWin: 'Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36',
  edge: 'Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36 Edg/131.0.2903.70',
  androidChrome: 'Mozilla/5.0 (Linux; Android 14; Pixel 8) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.6778.81 Mobile Safari/537.36',
  safariMac: 'Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.1 Safari/605.1.15',
  iphone: 'Mozilla/5.0 (iPhone; CPU iPhone OS 18_1 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) CriOS/131.0.6778.73 Mobile/15E148 Safari/604.1',
  firefoxLinux: 'Mozilla/5.0 (X11; Linux x86_64; rv:133.0) Gecko/20100101 Firefox/133.0',
};
assert.equal(B.browserName(UA.chromeWin), 'Chrome 131'); assert.equal(B.systemName(UA.chromeWin), 'Windows');
assert.equal(B.browserName(UA.edge), 'Edge 131');
assert.equal(B.browserName(UA.androidChrome), 'Chrome 131'); assert.equal(B.systemName(UA.androidChrome), 'Android 14');
assert.equal(B.browserName(UA.safariMac), 'Safari 18.1'); assert.equal(B.systemName(UA.safariMac), 'macOS');
assert.equal(B.browserName(UA.iphone), 'Chrome 131'); assert.equal(B.systemName(UA.iphone), 'iOS 18');
assert.equal(B.browserName(UA.firefoxLinux), 'Firefox 133'); assert.equal(B.systemName(UA.firefoxLinux), 'Linux');

assert.equal(B.connectionText('frost', 'usb'), 'USB (Web MIDI)');
assert.equal(B.connectionText('frost', 'ble'), 'Bluetooth (BLE-MIDI)');
assert.equal(B.connectionText('demo'), 'Demo (simulated pedal)');
assert.equal(B.connectionText('off'), 'Not connected');

const nav = { userAgent: UA.chromeWin, requestMIDIAccess() {}, bluetooth: {} };
const doc = { documentElement: { lang: 'es', dataset: { skin: 'frost' } } };
let asked = 0;
const info = await B.gather({ mode: () => 'frost', link: () => 'ble', firmware: async () => { asked++; return '0.3.0'; } }, { nav, doc, site: version });
assert.equal(asked, 1, 'the firmware version is the one thing read from the pedal');
assert.deepEqual(info, { site: version, firmware: '0.3.0', connection: 'Bluetooth (BLE-MIDI)', browser: 'Chrome 131', system: 'Windows', webMidi: true, webBluetooth: true, language: 'es', skin: 'frost' });
const off = await B.gather({ mode: () => 'off', firmware: async () => { throw new Error('not asked when off'); } }, { nav: { userAgent: '' }, doc, site: version });
assert.equal(off.firmware, 'not connected'); assert.equal(off.connection, 'Not connected');
const silent = await B.gather({ mode: () => 'frost', link: () => 'usb', firmware: async () => '' }, { nav, doc, site: version });
assert.equal(silent.firmware, 'did not answer');

const note = 'Bluetooth drops after a minute\nthen it reconnects';
const text = B.reportText(info, note);
for (const s of ['### What happened', note, `- Website: ${version}`, '- Firmware: 0.3.0', '- Connection: Bluetooth (BLE-MIDI)', '- Browser: Chrome 131', '- System: Windows', '- Web MIDI: yes'])
  assert.ok(text.includes(s), `report has "${s}"`);
assert.equal(B.issueTitle(note), 'Bug: Bluetooth drops after a minute');
assert.equal(B.issueTitle(''), 'Bug: web app');
const url = new URL(B.issueUrl(info, note));
assert.equal(url.origin + url.pathname, `https://github.com/${B.ISSUES_REPO}/issues/new`);
assert.equal(url.searchParams.get('body'), text); assert.equal(url.searchParams.get('labels'), 'bug');
assert.ok(B.issueUrl(info, 'x'.repeat(5000)).length < 8000, 'the address stays short enough for GitHub');
assert.ok(B.reportText(info, 'x'.repeat(5000)).includes('x'.repeat(B.MAX_NOTE)) && !B.reportText(info, 'x'.repeat(5000)).includes('x'.repeat(B.MAX_NOTE + 1)));
console.log(`Version ${version}: bug report checks passed`);
