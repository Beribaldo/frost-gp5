"""A local relay for TONE3000's API, OPTIONAL.

The website talks to TONE3000 (tone3000.com, API v1) straight from the browser. If TONE3000's API does not answer
the site's address from a browser (CORS), run this relay on the same computer and point the site at it:

  python tools/tone3000_proxy.py --origin https://your-frost-site.example
  then, in the browser console of the Frost site:  localStorage['frost-tone3000-proxy'] = 'http://127.0.0.1:8787'

It listens on 127.0.0.1 only, relays /api/v1/... to https://www.tone3000.com/api/v1/... and /fetch?url=... (a model
file) to TONE3000's own hosts and any --allow-host, and answers only pages from localhost or an --origin given.
It keeps nothing: the token the page sends goes to TONE3000 with the request and is not logged or stored. No account,
key or password is needed to run it. Remove the localStorage entry to stop using it.
"""
import argparse
import http.server
import sys
import urllib.error
import urllib.parse
import urllib.request

UPSTREAM = 'https://www.tone3000.com'
MAX_BYTES = 64 << 20
LOCAL = ('http://localhost', 'http://127.0.0.1')
PASS_REQUEST = ('Authorization', 'Content-Type', 'Accept')
PASS_RESPONSE = ('Content-Type', 'Content-Disposition')


def origin_allowed(origin, extra=()):
    """A page from localhost / 127.0.0.1 on any port, or exactly one of the --origin values."""
    if not origin:
        return False
    if origin in extra:
        return True
    return any(origin == base or (origin.startswith(base + ':') and origin[len(base) + 1:].isdigit()) for base in LOCAL)


def host_allowed(url, extra=()):
    """https on tone3000.com or one of its subdomains, or a host given with --allow-host."""
    u = urllib.parse.urlsplit(url)
    host = (u.hostname or '').lower()
    if host in extra:
        return u.scheme in ('https', 'http')
    return u.scheme == 'https' and (host == 'tone3000.com' or host.endswith('.tone3000.com'))


def target(path, upstream=UPSTREAM, allow_hosts=()):
    """The upstream URL for a request path, or None when the relay does not serve it."""
    u = urllib.parse.urlsplit(path)
    if u.path.startswith('/api/v1/') and '..' not in u.path:
        return upstream + u.path + ('?' + u.query if u.query else '')
    if u.path == '/fetch':
        url = urllib.parse.parse_qs(u.query).get('url', [''])[0]
        return url if host_allowed(url, allow_hosts) else None
    return None


def make_handler(origins=(), allow_hosts=(), upstream=UPSTREAM):
    class Relay(http.server.BaseHTTPRequestHandler):
        server_version = 'FrostTone3000Relay/1'

        def log_message(self, fmt, *args):   # no URLs, tokens or bodies in the log
            pass

        def cors(self):
            o = self.headers.get('Origin', '')
            if not origin_allowed(o, origins):
                return False
            self.send_header('Access-Control-Allow-Origin', o)
            self.send_header('Vary', 'Origin')
            return True

        def refuse(self, code, text):
            body = text.encode()
            self.send_response(code)
            self.cors()
            self.send_header('Content-Type', 'text/plain; charset=utf-8')
            self.send_header('Content-Length', str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_OPTIONS(self):
            if not origin_allowed(self.headers.get('Origin', ''), origins):
                return self.refuse(403, 'origin not allowed')
            self.send_response(204)
            self.cors()
            self.send_header('Access-Control-Allow-Methods', 'GET, POST')
            self.send_header('Access-Control-Allow-Headers', 'Authorization, Content-Type')
            self.send_header('Access-Control-Max-Age', '600')
            self.end_headers()

        def relay(self, method):
            if not origin_allowed(self.headers.get('Origin', ''), origins):
                return self.refuse(403, 'origin not allowed')
            url = target(self.path, upstream, allow_hosts)
            if not url:
                return self.refuse(404, 'not relayed')
            n = int(self.headers.get('Content-Length') or 0)
            if n > MAX_BYTES:
                return self.refuse(413, 'request too large')
            data = self.rfile.read(n) if method == 'POST' else None
            req = urllib.request.Request(url, data=data, method=method,
                                         headers={k: self.headers[k] for k in PASS_REQUEST if self.headers.get(k)})
            try:
                with urllib.request.urlopen(req, timeout=60) as r:
                    status, headers, body = r.status, r.headers, r.read(MAX_BYTES + 1)
            except urllib.error.HTTPError as e:
                status, headers, body = e.code, e.headers, e.read(MAX_BYTES + 1)
            except (urllib.error.URLError, OSError) as e:
                return self.refuse(502, f'TONE3000 could not be reached: {getattr(e, "reason", e)}')
            if len(body) > MAX_BYTES:
                return self.refuse(502, 'answer too large')
            self.send_response(status)
            self.cors()
            for k in PASS_RESPONSE:
                if headers.get(k):
                    self.send_header(k, headers[k])
            self.send_header('Content-Length', str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            self.relay('GET')

        def do_POST(self):
            self.relay('POST')
    return Relay


def make_server(port=8787, origins=(), allow_hosts=(), upstream=UPSTREAM):
    return http.server.ThreadingHTTPServer(('127.0.0.1', port), make_handler(tuple(origins), tuple(h.lower() for h in allow_hosts), upstream))


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--port', type=int, default=8787)
    ap.add_argument('--origin', action='append', default=[], help='a site allowed to use the relay besides localhost (exact, e.g. https://example.github.io)')
    ap.add_argument('--allow-host', action='append', default=[], help='another host model files may be fetched from')
    ap.add_argument('--upstream', default=UPSTREAM, help=argparse.SUPPRESS)
    a = ap.parse_args(argv)
    srv = make_server(a.port, a.origin, a.allow_host, a.upstream)
    print(f'TONE3000 relay on http://127.0.0.1:{srv.server_address[1]} (Ctrl+C to stop)', flush=True)
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == '__main__':
    sys.exit(main())
