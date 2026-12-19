// TONE3000 (tone3000.com): pick a NAM capture or a cabinet IR there and load it straight into the Models page.
// TONE3000's public API v1 uses OAuth 2.0 with PKCE: the page opens TONE3000's own "select a tone" window, the user signs
// in and picks there, and TONE3000 sends back a one-time code and the tone's id. The code is exchanged for a short-lived
// token (no secret: PKCE), which lists the tone's files and downloads the chosen one. Nothing is stored after the tab
// closes. Using it needs a client id from TONE3000's developer settings (an app registered by the site's owner, under
// TONE3000's terms and design requirements); without one, CLIENT_ID stays empty and the page offers the plain way:
// open tone3000.com, download the file there, and drop it here.
export const SITE = 'https://www.tone3000.com';
export const API = SITE + '/api/v1';
/** The publishable client id of this site's TONE3000 app. Empty: not registered, so only the download-and-drop way. */
export const CLIENT_ID = '';
/** Where a local relay (tools/tone3000_proxy.py) is set, if TONE3000's API does not answer this site from the browser. */
export const PROXY_KEY = 'frost-tone3000-proxy';
/** NAM sizes in the order Frost prefers them: A2 "lite" converts fastest and fits the pedal best. */
export const SIZES = ['lite', 'standard', 'feather', 'nano', 'custom'];

export function base64url(bytes) {
  let s = ''; for (const b of bytes) s += String.fromCharCode(b);
  return btoa(s).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
}
/** A PKCE pair: a random 43..128-character verifier and its S256 challenge. */
export async function pkcePair(c = globalThis.crypto) {
  const verifier = base64url(c.getRandomValues(new Uint8Array(48)));
  const challenge = base64url(new Uint8Array(await c.subtle.digest('SHA-256', new TextEncoder().encode(verifier))));
  return { verifier, challenge };
}
/** TONE3000's authorize URL for picking one tone. kind 'amps': NAM captures; 'cabs': IRs. */
export function authorizeUrl({ clientId, redirectUri, challenge, state, kind }) {
  const q = new URLSearchParams({ client_id: clientId, redirect_uri: redirectUri, response_type: 'code', code_challenge: challenge,
    code_challenge_method: 'S256', state, prompt: 'select_tone' });
  if (kind === 'cabs') q.set('format', 'ir'); else if (kind === 'amps') { q.set('format', 'nam'); q.set('architecture', '2'); }
  return `${SITE}/oauth/authorize?${q}`;
}
/** What TONE3000 put on the redirect: { code, state, toneId, canceled, error }. */
export function parseCallback(search) {
  const q = new URLSearchParams(search);
  return { code: q.get('code'), state: q.get('state'), toneId: q.get('tone_id'), canceled: q.get('canceled') === 'true', error: q.get('error') };
}
/** The API base: TONE3000 itself, or a local relay the user set up (an http://127.0.0.1 or http://localhost address only). */
export function apiBase(storage = globalThis.localStorage) {
  const p = storage?.getItem?.(PROXY_KEY);
  return p && /^http:\/\/(127\.0\.0\.1|localhost)(:\d+)?\/?$/.test(p) ? p.replace(/\/$/, '') + '/api/v1' : API;
}
/** Exchange the one-time code for a token (PKCE: no secret). */
export async function exchangeCode({ code, verifier, redirectUri, clientId = CLIENT_ID, base = API, fetchFn = fetch }) {
  const r = await fetchFn(`${base}/oauth/token`, { method: 'POST', headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
    body: new URLSearchParams({ grant_type: 'authorization_code', code, code_verifier: verifier, redirect_uri: redirectUri, client_id: clientId }) });
  if (!r.ok) throw new Error(`TONE3000 refused the sign-in (${r.status}).`);
  const j = await r.json(); if (!j.access_token) throw new Error('TONE3000 sent no access token.');
  return j.access_token;
}
async function getJson(url, token, fetchFn) {
  const r = await fetchFn(url, { headers: { Authorization: `Bearer ${token}` } });
  if (!r.ok) throw new Error(`TONE3000 answered ${r.status}.`);
  return r.json();
}
/** The tone and its downloadable files. */
export async function toneFiles({ toneId, token, base = API, fetchFn = fetch }) {
  const tone = await getJson(`${base}/tones/${encodeURIComponent(toneId)}`, token, fetchFn).catch(() => null);
  const list = await getJson(`${base}/models?tone_id=${encodeURIComponent(toneId)}`, token, fetchFn);
  return { tone, models: Array.isArray(list) ? list : list?.data ?? [] };
}
/** The files Frost can use, best first: for AMP models only NAM A2 captures (lite first); for cabinets every IR. */
export function usable(models, kind) {
  const rank = m => { const k = SIZES.indexOf(String(m.size ?? '').toLowerCase()); return k < 0 ? SIZES.length : k; };
  if (kind === 'cabs') return models.filter(m => m.model_url);   // the picker only offers IR tones for cabinets
  return models.filter(m => m.model_url && String(m.architecture_version ?? '') === '2').sort((a, b) => rank(a) - rank(b));
}
/** A file name for a TONE3000 model, with the extension Frost's import goes by. */
export function fileName(m, tone, kind) {
  const base = String(m.name || tone?.title || tone?.name || 'tone3000').replace(/[^\w .+-]+/g, ' ').replace(/ +/g, ' ').trim().slice(0, 40) || 'tone3000';
  return base + (kind === 'cabs' ? '.wav' : '.nam');
}
/** The local relay's root (http://127.0.0.1:PORT), or '' when the page talks to TONE3000 directly. */
export function relayRoot(storage = globalThis.localStorage) { const b = apiBase(storage); return b === API ? '' : b.replace(/\/api\/v1$/, ''); }
/** Download one model file (the model URL needs the token too), through the relay when one is set. */
export async function download({ model, token, relay = '', fetchFn = fetch }) {
  const url = relay ? `${relay}/fetch?url=${encodeURIComponent(model.model_url)}` : model.model_url;
  const r = await fetchFn(url, { headers: { Authorization: `Bearer ${token}` } });
  if (!r.ok) throw new Error(`TONE3000 download failed (${r.status}).`);
  return new Uint8Array(await r.arrayBuffer());
}
/** The creator credit TONE3000 asks apps to show. */
export function credit(tone) {
  const who = tone?.user?.username || tone?.creator?.username || tone?.username;
  return who ? `by ${who} on TONE3000` : 'from TONE3000';
}
