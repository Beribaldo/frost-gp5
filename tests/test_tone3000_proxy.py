"""The optional local TONE3000 relay: localhost only, allowed pages and hosts only, headers passed as needed."""
import http.server
import sys
import threading
import unittest
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import tone3000_proxy as relay  # noqa: E402

SEEN = []


class Upstream(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def answer(self, body, code=200, kind='application/json'):
        self.send_response(code)
        self.send_header('Content-Type', kind)
        self.send_header('Set-Cookie', 'secret=1')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        SEEN.append(('GET', self.path, self.headers.get('Authorization'), self.headers.get('Origin')))
        if self.path.startswith('/api/v1/models'):
            return self.answer(b'[{"model_url":"x"}]')
        if self.path == '/files/a.nam':
            return self.answer(b'NAMDATA', kind='application/octet-stream')
        self.answer(b'{"error":"no"}', 401)

    def do_POST(self):
        n = int(self.headers.get('Content-Length') or 0)
        SEEN.append(('POST', self.path, self.rfile.read(n), self.headers.get('Content-Type')))
        self.answer(b'{"access_token":"t"}')


def serve(srv):
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    return srv


class RelayRules(unittest.TestCase):
    def test_origins(self):
        ok = relay.origin_allowed
        for o in ('http://localhost', 'http://localhost:8000', 'http://127.0.0.1:5173'):
            self.assertTrue(ok(o), o)
        for o in ('', 'null', 'https://localhost', 'http://localhost.evil.com', 'http://localhost:80x', 'http://127.0.0.1.evil.com', 'https://evil.com'):
            self.assertFalse(ok(o), o)
        self.assertTrue(ok('https://me.github.io', ('https://me.github.io',)))
        self.assertFalse(ok('https://me.github.io.evil.com', ('https://me.github.io',)))

    def test_hosts_and_paths(self):
        h = relay.host_allowed
        self.assertTrue(h('https://www.tone3000.com/x'))
        self.assertTrue(h('https://cdn.tone3000.com/a.nam'))
        self.assertFalse(h('http://www.tone3000.com/x'), 'plain http to TONE3000 is refused')
        self.assertFalse(h('https://tone3000.com.evil.com/x'))
        self.assertFalse(h('https://evil.com/?tone3000.com'))
        self.assertFalse(h('file:///etc/passwd'))
        self.assertTrue(h('https://files.example.com/a.wav', ('files.example.com',)))
        t = relay.target
        self.assertEqual(t('/api/v1/models?tone_id=5'), 'https://www.tone3000.com/api/v1/models?tone_id=5')
        self.assertIsNone(t('/api/v1/../../admin'))
        self.assertIsNone(t('/other'))
        self.assertIsNone(t('/fetch?url=https%3A%2F%2Fevil.com%2Fa'))
        self.assertEqual(t('/fetch?url=https%3A%2F%2Fcdn.tone3000.com%2Fa.nam'), 'https://cdn.tone3000.com/a.nam')


class RelayServer(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.up = serve(http.server.ThreadingHTTPServer(('127.0.0.1', 0), Upstream))
        up = f'http://127.0.0.1:{cls.up.server_address[1]}'
        cls.srv = serve(relay.make_server(0, ['https://me.github.io'], ['127.0.0.1'], up))
        cls.base = f'http://127.0.0.1:{cls.srv.server_address[1]}'
        cls.upbase = up

    @classmethod
    def tearDownClass(cls):
        for s in (cls.srv, cls.up):
            s.shutdown()
            s.server_close()

    def call(self, path, origin='http://localhost:8000', method='GET', data=None, headers=None):
        h = {'Origin': origin, **(headers or {})}
        req = urllib.request.Request(self.base + path, data=data, method=method, headers=h)
        try:
            with urllib.request.urlopen(req, timeout=10) as r:
                return r.status, dict(r.headers), r.read()
        except urllib.error.HTTPError as e:
            return e.code, dict(e.headers), e.read()

    def test_listens_on_localhost_only(self):
        self.assertEqual(self.srv.server_address[0], '127.0.0.1')

    def test_api_get_passes_the_token_and_adds_cors(self):
        SEEN.clear()
        code, h, body = self.call('/api/v1/models?tone_id=7', headers={'Authorization': 'Bearer abc', 'Cookie': 'mine=1'})
        self.assertEqual(code, 200)
        self.assertEqual(body, b'[{"model_url":"x"}]')
        self.assertEqual(h['Access-Control-Allow-Origin'], 'http://localhost:8000')
        self.assertNotIn('Set-Cookie', h, 'upstream cookies are not passed on')
        self.assertEqual(SEEN[-1][:3], ('GET', '/api/v1/models?tone_id=7', 'Bearer abc'))
        self.assertIsNone(SEEN[-1][3], 'the page origin is not sent upstream')

    def test_token_exchange_post(self):
        SEEN.clear()
        code, h, body = self.call('/api/v1/oauth/token', origin='https://me.github.io', method='POST', data=b'grant_type=authorization_code&code=c',
                                  headers={'Content-Type': 'application/x-www-form-urlencoded'})
        self.assertEqual((code, body), (200, b'{"access_token":"t"}'))
        self.assertEqual(h['Access-Control-Allow-Origin'], 'https://me.github.io')
        self.assertEqual(SEEN[-1], ('POST', '/api/v1/oauth/token', b'grant_type=authorization_code&code=c', 'application/x-www-form-urlencoded'))

    def test_errors_are_passed_with_cors(self):
        code, h, _ = self.call('/api/v1/tones/9')
        self.assertEqual(code, 401)
        self.assertEqual(h['Access-Control-Allow-Origin'], 'http://localhost:8000')

    def test_file_fetch_from_an_allowed_host(self):
        url = urllib.parse.quote(self.upbase + '/files/a.nam', safe='')
        code, _, body = self.call('/fetch?url=' + url)
        self.assertEqual((code, body), (200, b'NAMDATA'))

    def test_refusals(self):
        self.assertEqual(self.call('/api/v1/models', origin='https://evil.com')[0], 403)
        self.assertEqual(self.call('/api/v1/models', origin='')[0], 403)
        self.assertEqual(self.call('/fetch?url=' + urllib.parse.quote('https://evil.com/a', safe=''))[0], 404)
        self.assertEqual(self.call('/elsewhere')[0], 404)

    def test_preflight(self):
        code, h, _ = self.call('/api/v1/oauth/token', method='OPTIONS')
        self.assertEqual(code, 204)
        self.assertIn('Authorization', h['Access-Control-Allow-Headers'])
        self.assertEqual(self.call('/api/v1/oauth/token', origin='https://evil.com', method='OPTIONS')[0], 403)


if __name__ == '__main__':
    unittest.main()
