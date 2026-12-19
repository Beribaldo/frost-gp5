// "Report a bug": a short report for a GitHub issue, made in this browser. It holds the website's version, the
// pedal's firmware version, how the pedal is connected (USB / Web MIDI, Bluetooth / BLE-MIDI, demo or not at all),
// the browser and system, the interface language and skin, and the player's own words. No preset names, no files,
// nothing else about the pedal or the person. Nothing is sent by itself: the player opens a pre-filled issue or
// copies the text. The longer Diagnostic report (diagnostic.js) stays for what this one leaves out.

/** Where issues go: the repository this website is published from. */
export const ISSUES_REPO = 'ignapams-lang/frost-gp5';
export const MAX_NOTE = 2000;

/** "Chrome 131", "Edge 131", "Firefox 133", "Safari 18", "Opera 115", "Samsung Internet 27", or the first word. */
export function browserName(ua = '') {
  const m = (re, name) => { const x = ua.match(re); return x ? `${name} ${x[1]}` : null; };
  return m(/Edg(?:e|A|iOS)?\/(\d+)/, 'Edge') || m(/OPR\/(\d+)/, 'Opera') || m(/SamsungBrowser\/(\d+)/, 'Samsung Internet')
    || m(/Firefox\/(\d+)/, 'Firefox') || m(/FxiOS\/(\d+)/, 'Firefox') || m(/CriOS\/(\d+)/, 'Chrome')
    || m(/Chrome\/(\d+)/, 'Chrome') || (/Safari\//.test(ua) ? m(/Version\/(\d+(?:\.\d+)?)/, 'Safari') : null)
    || (ua.split(/[\s/]/)[0] || 'unknown');
}
/** "Windows", "macOS", "Android 14", "iOS 18", "ChromeOS", "Linux" or "unknown". */
export function systemName(ua = '', platform = '') {
  let x;
  if ((x = ua.match(/Android (\d+)/))) return `Android ${x[1]}`;
  if ((x = ua.match(/(?:iPhone|iPad|iPod).*? OS (\d+)/))) return `iOS ${x[1]}`;
  if (/CrOS/.test(ua)) return 'ChromeOS';
  if (/Windows/.test(ua)) return 'Windows';
  if (/Mac OS X|Macintosh/.test(ua)) return /Mobile/.test(ua) ? 'iPadOS' : 'macOS';
  if (/Linux/.test(ua)) return 'Linux';
  return platform || 'unknown';
}
/** How the page reaches the pedal, in words. mode: off | connecting | frost | demo; link: usb | ble. */
export function connectionText(mode, link) {
  if (mode === 'frost') return link === 'ble' ? 'Bluetooth (BLE-MIDI)' : 'USB (Web MIDI)';
  if (mode === 'demo') return 'Demo (simulated pedal)';
  if (mode === 'connecting') return 'Connecting';
  return 'Not connected';
}

/** The facts the report holds; hooks: mode(), link(), firmware() -> Promise<string>. */
export async function gather(hooks, { nav = globalThis.navigator, doc = globalThis.document, site = '' } = {}) {
  const mode = hooks.mode?.() || 'off';
  let firmware = '';
  if (mode === 'frost') { try { firmware = (await hooks.firmware?.()) || ''; } catch { firmware = ''; } }
  const ua = nav?.userAgent || '';
  return {
    site: site || 'unknown',
    firmware: mode === 'frost' ? firmware || 'did not answer' : mode === 'demo' ? 'demo' : 'not connected',
    connection: connectionText(mode, hooks.link?.()),
    browser: browserName(ua), system: systemName(ua, nav?.platform),
    webMidi: !!nav?.requestMIDIAccess, webBluetooth: !!nav?.bluetooth,
    language: doc?.documentElement?.lang || 'en', skin: doc?.documentElement?.dataset?.skin || 'frost',
  };
}

const ROWS = [['Website', 'site'], ['Firmware', 'firmware'], ['Connection', 'connection'], ['Browser', 'browser'], ['System', 'system'], ['Language', 'language'], ['Skin', 'skin']];
/** The facts as lines, the same in the copy and in the issue. */
export function infoLines(i) {
  return [...ROWS.map(([label, k]) => `- ${label}: ${i[k]}`), `- Web MIDI: ${i.webMidi ? 'yes' : 'no'} · Web Bluetooth: ${i.webBluetooth ? 'yes' : 'no'}`];
}
/** The whole report: the player's words, then the facts (Markdown, for a GitHub issue). */
export function reportText(info, note = '') {
  const said = String(note).trim().slice(0, MAX_NOTE);
  return ['### What happened', '', said || '(describe what you did, what happened and what you expected)', '', '### Setup', '', ...infoLines(info), ''].join('\n');
}
/** An issue's title: the first line of the note, short. */
export function issueTitle(note = '') {
  const first = String(note).trim().split('\n')[0].replace(/\s+/g, ' ').slice(0, 70);
  return 'Bug: ' + (first || 'web app');
}
/** The pre-filled "new issue" address on GitHub. */
export function issueUrl(info, note = '', repo = ISSUES_REPO) {
  const q = new URLSearchParams({ title: issueTitle(note), body: reportText(info, note), labels: 'bug' });
  return `https://github.com/${repo}/issues/new?${q}`;
}

/** The dialog: the player's words, the facts it will send along, "Open a GitHub issue" and "Copy". */
export function openBugReport(hooks, { site, toast, openDiagnostic } = {}) {
  let dlg = document.getElementById('bug-dialog');
  if (!dlg) {
    dlg = document.createElement('dialog'); dlg.id = 'bug-dialog'; dlg.className = 'diagdialog bugdialog';
    dlg.setAttribute('aria-labelledby', 'bug-title');
    dlg.innerHTML = `<form method="dialog" class="diagform">
      <h2 id="bug-title">Report a bug</h2>
      <p class="hint">Say what you did, what happened and what you expected. The report adds the versions, how the pedal is connected and your browser; no preset names, no files. Nothing is sent by itself: open a GitHub issue with it, or copy it.</p>
      <label><span class="inputlabel">What happened</span><textarea data-role="note" rows="4" maxlength="${MAX_NOTE}"></textarea></label>
      <div class="paneltitle">Sent with it</div>
      <ul class="buginfo" data-role="info" data-i18n-skip></ul>
      <div class="diagrow"><a class="btn primary" data-role="issue" target="_blank" rel="noopener">Open a GitHub issue</a><button type="button" class="btn ghost" data-role="copy">Copy info</button><button type="button" class="btn ghost small" data-role="diag">Full diagnostic report</button><button class="btn ghost" value="close">Close</button></div>
      <span class="micro">GitHub asks you to sign in to open an issue. Without an account, copy the info and send it another way.</span>
    </form>`;
    document.body.append(dlg);
  }
  const q = r => dlg.querySelector(`[data-role="${r}"]`);
  let info = null;
  const paint = () => {
    if (!info) return;
    q('info').replaceChildren(...infoLines(info).map(t => { const li = document.createElement('li'); li.textContent = t.replace(/^- /, ''); return li; }));
    q('issue').href = issueUrl(info, q('note').value);
  };
  q('note').oninput = paint;
  q('copy').onclick = async () => {
    try { await navigator.clipboard.writeText(reportText(info, q('note').value)); toast?.('Copied.', 'ok'); }
    catch { toast?.('Could not copy: select the text and copy it.', 'bad'); }
  };
  q('diag').hidden = !openDiagnostic;
  q('diag').onclick = () => { dlg.close(); openDiagnostic?.(); };
  q('info').replaceChildren(); q('issue').removeAttribute('href'); q('copy').disabled = true;
  if (!dlg.open) dlg.showModal();
  gather(hooks, { site }).then(i => { info = i; q('copy').disabled = false; paint(); });
  return dlg;
}
