// TONE3000 (web/tone3000.js): the PKCE pair and authorize address follow OAuth 2.0 S256, the callback is read back,
// only NAM A2 captures (lite first) or IRs are offered, every API call carries the token, and a local relay is used only
// at a localhost address.
import assert from 'node:assert/strict';
import fs from 'node:fs/promises';
import { createHash, webcrypto } from 'node:crypto';
const root = new URL('../../web/', import.meta.url);
const app = await fs.readFile(new URL('app.js', root), 'utf8');
const version = app.match(/export const VERSION = '([^']+)'/)[1];
const T = await import(new URL(`tone3000.js?v=${version}`, root));

// PKCE: a 64-character url-safe verifier; the challenge is base64url(SHA-256(verifier)), no padding.
const { verifier, challenge } = await T.pkcePair(webcrypto);
assert.match(verifier, /^[A-Za-z0-9_-]{43,128}$/);
assert.equal(challenge, createHash('sha256').update(verifier).digest('base64url'));
assert.notEqual((await T.pkcePair(webcrypto)).verifier, verifier, 'a new verifier every time');
assert.equal(T.base64url(new Uint8Array([251, 255, 191])), '-_-_');

// The authorize address: TONE3000's own page, PKCE S256, select one tone, filtered by kind.
const a = new URL(T.authorizeUrl({ clientId: 'pk_test', redirectUri: 'https://me.example/frost/tone3000_callback.html', challenge, state: 's1', kind: 'amps' }));
assert.equal(a.origin + a.pathname, 'https://www.tone3000.com/oauth/authorize');
const q = Object.fromEntries(a.searchParams);
assert.deepEqual(q, { client_id: 'pk_test', redirect_uri: 'https://me.example/frost/tone3000_callback.html', response_type: 'code', code_challenge: challenge,
  code_challenge_method: 'S256', state: 's1', prompt: 'select_tone', format: 'nam', architecture: '2' });
assert.equal(new URL(T.authorizeUrl({ clientId: 'x', redirectUri: 'r', challenge: 'c', state: 's', kind: 'cabs' })).searchParams.get('format'), 'ir');
assert.deepEqual(T.parseCallback('?code=abc&state=s1&tone_id=42'), { code: 'abc', state: 's1', toneId: '42', canceled: false, error: null });
assert.equal(T.parseCallback('?canceled=true&state=s1').canceled, true);
assert.equal(T.CLIENT_ID, '', 'no client id is shipped: the site owner registers the app');

// The relay is used only at a localhost address.
const store = v => ({ getItem: () => v });
assert.equal(T.apiBase(store(null)), T.API);
assert.equal(T.apiBase(store('http://127.0.0.1:8787')), 'http://127.0.0.1:8787/api/v1');
assert.equal(T.apiBase(store('http://localhost:9000/')), 'http://localhost:9000/api/v1');
for (const bad of ['https://evil.com', 'http://127.0.0.1.evil.com:8787', 'http://localhost:80/x', 'javascript:alert(1)']) assert.equal(T.apiBase(store(bad)), T.API, bad);
assert.equal(T.relayRoot(store('http://127.0.0.1:8787')), 'http://127.0.0.1:8787');
assert.equal(T.relayRoot(store(null)), '');

// Which files are offered.
const models = [
  { name: 'Std', size: 'standard', architecture_version: '2', model_url: 'u1' },
  { name: 'A1', size: 'standard', architecture_version: '1', model_url: 'u2' },
  { name: 'Lite', size: 'lite', architecture_version: '2', model_url: 'u3' },
  { name: 'Nano', size: 'nano', architecture_version: '2', model_url: 'u4' },
  { name: 'NoUrl', size: 'lite', architecture_version: '2' },
];
assert.deepEqual(T.usable(models, 'amps').map(m => m.name), ['Lite', 'Std', 'Nano'], 'A2 only, lite first; A1 cannot be converted');
assert.deepEqual(T.usable([{ name: 'ir', model_url: 'w' }, { name: 'x' }], 'cabs').map(m => m.name), ['ir']);
assert.equal(T.fileName({ name: 'Plexi/Crunch <A2>' }, null, 'amps'), 'Plexi Crunch A2.nam');
assert.equal(T.fileName({}, { title: 'Greenback 4x12' }, 'cabs'), 'Greenback 4x12.wav');
assert.equal(T.credit({ user: { username: 'ampfan' } }), 'by ampfan on TONE3000');
assert.equal(T.credit(null), 'from TONE3000');

// The calls: the code exchange is a form POST with the verifier and no secret; reads and downloads carry the token.
const calls = [];
const fake = async (url, opt = {}) => {
  calls.push({ url, ...opt });
  if (url.endsWith('/oauth/token')) return { ok: true, json: async () => ({ access_token: 'tok', token_type: 'bearer' }) };
  if (url.includes('/tones/')) return { ok: true, json: async () => ({ title: 'Plexi', user: { username: 'ampfan' } }) };
  if (url.includes('/models?')) return { ok: true, json: async () => ({ data: models }) };
  if (url.includes('u3')) return { ok: true, arrayBuffer: async () => new Uint8Array([1, 2, 3]).buffer };
  return { ok: false, status: 404 };
};
const token = await T.exchangeCode({ code: 'c0de', verifier, redirectUri: 'https://me.example/cb', clientId: 'pk', fetchFn: fake });
assert.equal(token, 'tok');
const body = Object.fromEntries(new URLSearchParams(calls[0].body));
assert.deepEqual(body, { grant_type: 'authorization_code', code: 'c0de', code_verifier: verifier, redirect_uri: 'https://me.example/cb', client_id: 'pk' });
assert.equal(calls[0].method, 'POST'); assert.equal(calls[0].headers['Content-Type'], 'application/x-www-form-urlencoded');
assert.ok(!('client_secret' in body));
const { tone, models: got } = await T.toneFiles({ toneId: '42', token, fetchFn: fake });
assert.equal(tone.title, 'Plexi'); assert.equal(got.length, 5);
assert.equal(calls.at(-1).url, 'https://www.tone3000.com/api/v1/models?tone_id=42');
assert.equal(calls.at(-1).headers.Authorization, 'Bearer tok');
const bytes = await T.download({ model: T.usable(got, 'amps')[0], token, fetchFn: fake });
assert.deepEqual(Array.from(bytes), [1, 2, 3]); assert.equal(calls.at(-1).headers.Authorization, 'Bearer tok');
await T.download({ model: { model_url: 'https://cdn.tone3000.com/u3.nam' }, token, relay: 'http://127.0.0.1:8787', fetchFn: fake });
assert.equal(calls.at(-1).url, 'http://127.0.0.1:8787/fetch?url=https%3A%2F%2Fcdn.tone3000.com%2Fu3.nam');
await assert.rejects(T.exchangeCode({ code: 'x', verifier, redirectUri: 'r', fetchFn: async () => ({ ok: false, status: 400 }) }), /refused/);
await assert.rejects(T.download({ model: { model_url: 'nope' }, token, fetchFn: fake }), /404/);
console.log('tone3000 ok');
