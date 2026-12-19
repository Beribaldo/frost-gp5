// The INPUT end of the signal chain, pressed: GLOBAL SETTINGS -> AUDIO -> INSTRUMENT (GTR / BASS), as on the pedal.
// Read from the global settings record (glb-0 byte 31: choice + 1, 0 = not saved by a firmware that has it) and set
// with CC 45 on channel 16 (0 GTR, 127 BASS; docs/MIDI Command.md), like the footswitch light colours. The pedal
// saves it 1.5 s later; the panel reads the record back to confirm, so a firmware without INSTRUMENT, which ignores
// CC 45, is told apart and the choice is turned off instead of pretending.

export const INSTRUMENT_BYTE = 31, INSTRUMENT_CC = 45, SAVE_WAIT_MS = 2300;

/** 'gtr', 'bass', or null when the record does not say (an older firmware, or never saved since). */
export function instrumentOf(group) {
  const b = group?.[INSTRUMENT_BYTE];
  return b === 1 ? 'gtr' : b === 2 ? 'bass' : null;
}
/** The channel-16 message that sets it. */
export const instrumentMessage = bass => [0xbf, INSTRUMENT_CC, bass ? 127 : 0];

const pause = ms => new Promise(r => setTimeout(r, ms));

/** Set the instrument and confirm it from the record: 'saved', 'default' (GTR asked and the record still says nothing: GTR is
 *  what the pedal plays either way, so the choice stays open), 'unsupported' (the record did not follow) or 'failed'. */
export async function setInstrument(bass, { send, read, wait = pause, waitMs = SAVE_WAIT_MS }) {
  try { send(instrumentMessage(bass)); } catch { return 'failed'; }
  await wait(waitMs);
  let group; try { group = await read(); } catch { return 'failed'; }
  if (!group) return 'failed';
  const now = instrumentOf(group);
  if (now === (bass ? 'bass' : 'gtr')) return 'saved';
  return !bass && now === null ? 'default' : 'unsupported';   // a firmware may skip saving a GTR it already has (issue #69)
}

let ignoredBy = null;   // the connection whose firmware ignored CC 45: keep the choice off until a new connection
export function resetInstrumentSupport() { ignoredBy = null; }

/** The panel. hooks: connected() -> bool, read() -> glb-0 bytes or null, send(bytes), device() -> the current connection (optional). */
export function openInputPanel(hooks) {
  let dlg = document.getElementById('input-dialog');
  if (!dlg) {
    dlg = document.createElement('dialog'); dlg.id = 'input-dialog'; dlg.className = 'diagdialog inputdialog';
    dlg.setAttribute('aria-labelledby', 'input-title');
    dlg.innerHTML = `<form method="dialog" class="diagform">
      <h2 id="input-title">Input</h2>
      <div class="paneltitle">Instrument</div>
      <div class="inputseg" role="radiogroup" aria-label="Instrument">
        <button type="button" role="radio" data-v="gtr">GTR</button><button type="button" role="radio" data-v="bass">BASS</button>
      </div>
      <p class="hint">With BASS, every amp and drive you add from now on starts with INSTR at BASS. GTR is the default. Effects already in your chain and presets keep their own INSTR. Same as GLOBAL SETTINGS → AUDIO → INSTRUMENT on the pedal.</p>
      <p class="micro" data-role="state" role="status"></p>
      <div class="diagrow"><button class="btn ghost" value="close">Close</button></div>
    </form>`;
    document.body.append(dlg);
  }
  const state = dlg.querySelector('[data-role="state"]'), buttons = [...dlg.querySelectorAll('.inputseg button')];
  const show = v => buttons.forEach(b => { b.setAttribute('aria-checked', String(b.dataset.v === v)); b.classList.toggle('on', b.dataset.v === v); });
  const enable = on => buttons.forEach(b => { b.disabled = !on; });
  let busy = false;
  const off = text => { enable(false); state.textContent = text; };
  const NOT_YET = 'This pedal\'s firmware has no INSTRUMENT setting yet. It comes with the next Frost build.';
  buttons.forEach(b => {
    b.onclick = async () => {
      if (busy || b.disabled) return;
      busy = true; enable(false); show(b.dataset.v); state.textContent = 'Setting it on the pedal…';
      const r = await setInstrument(b.dataset.v === 'bass', { send: hooks.send, read: hooks.read });
      busy = false;
      if (r === 'saved') { enable(true); state.textContent = 'Saved on the pedal.'; }
      else if (r === 'default') { enable(true); state.textContent = 'GTR (the default).'; }
      else if (r === 'unsupported') { ignoredBy = hooks.device?.() ?? true; show(null); off(NOT_YET); }
      else { enable(true); state.textContent = 'The pedal did not answer. Try again.'; }
    };
  });
  show(null); enable(false);
  if (!dlg.open) dlg.showModal();
  if (!hooks.connected()) { off('Connect the GP-5 to see and change its input.'); return dlg; }
  if (ignoredBy !== null && (ignoredBy === true || ignoredBy === hooks.device?.())) { off(NOT_YET); return dlg; }
  state.textContent = 'Reading the pedal…';
  Promise.resolve().then(hooks.read).then(group => {
    if (!group) { off('Could not read the pedal\'s settings.'); return; }
    const v = instrumentOf(group);
    show(v || 'gtr'); enable(true);
    state.textContent = v ? '' : 'Not set on this pedal yet (GTR). An older firmware has no INSTRUMENT setting: then a choice here is not kept.';
  }).catch(() => off('Could not read the pedal\'s settings.'));
  return dlg;
}
