"""web_site.py [PORT_FILE]: a small web site on 127.0.0.1 for the browser's tests, with the network's delays put in.
/slow.html comes in pieces, /count tells how many connections were made."""
import http.server, os, sys, threading, time
DELAY = float(os.environ.get('DELAY', '0.05'))
conns = [0]
PIECES = ['<!doctype html><html><head><title>Sl', 'ow</title><link rel=stylesheet href=/a.css><script>window.early=document.body?1:0</scr', 'ipt></head><body><p id=one title="a>b">caf', 'é &am', 'p; tea</p><!-- not > ye', 't --><ul><li>x<li>y',
          '</ul><textarea>raw <b> te', 'xt</textarea><script src=/s.js></script><p id=two>seen ', 'whole</p><img src=/p.png></body></html>']
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def setup(self): conns[0] += 1; super().setup(); 
    def log_message(self, *a): pass
    def head(self, type, n=None, code=200, *more):
        self.send_response(code); self.send_header('Content-Type', type)
        if n is None: self.send_header('Transfer-Encoding', 'chunked')
        else: self.send_header('Content-Length', str(n))
        for k, v in more: self.send_header(k, v)
        self.end_headers()
    def whole(self, type, b, code=200, *more): self.head(type, len(b), code, *more); self.wfile.write(b) if self.command != 'HEAD' else None
    def do_HEAD(self): self.do_GET()
    def do_POST(self):
        b = self.rfile.read(int(self.headers.get('Content-Length') or 0)); self.whole('text/plain', b'%s|%s' % ((self.headers.get('content-type') or '').encode(), b))
    def do_GET(self):
        p = self.path.split('?')[0]
        if p == '/slow.html':
            self.head('text/html; charset=utf-8', None, 200, ('Set-Cookie', 'k=v'))
            data = ''.join(PIECES).encode(); cuts = []; at = 0
            for x in PIECES: at += len(x.encode()); cuts.append(at)
            cuts[2] -= 0; cuts[3 - 1] += 1                      # (inside the é)
            at = 0
            for c in cuts:
                part = data[at:c]; at = c
                if part: self.wfile.write(b'%x\r\n%s\r\n' % (len(part), part)); self.wfile.flush(); time.sleep(DELAY)
            self.wfile.write(b'0\r\n\r\n'); return
        time.sleep(DELAY)
        if p == '/count': return self.whole('text/plain', str(conns[0]).encode())
        if p == '/a.css': return self.whole('text/css', b'#one{color:red;height:40px}')
        if p == '/s.js': return self.whole('text/javascript', b'window.ran=[!!document.getElementById("one"),!!document.getElementById("two"),document.cookie].join()')
        if p == '/to': return self.whole('text/plain', b'', 302, ('Location', '/slow.html'))
        if p == '/latin': return self.whole('text/html', '<meta charset=latin1><title>é</title>'.encode('latin1'))
        if p == '/bytes': return self.whole('application/octet-stream', bytes(range(256)) * 4096)
        self.whole('text/html', b'<title>None</title><p>none', 404)
s = http.server.ThreadingHTTPServer(('127.0.0.1', 0), H); s.daemon_threads = True
if len(sys.argv) > 1: open(sys.argv[1], 'w').write(str(s.server_port))
else: print(s.server_port, flush=True)
threading.Timer(300, lambda: os._exit(0)).start()
s.serve_forever()
