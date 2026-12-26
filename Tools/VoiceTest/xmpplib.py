"""Tiny XMPP test client (stdlib only): raw TCP with STARTTLS, or WebSocket (RFC 7395)."""
import os, socket, ssl, base64, time, re, struct
HOST = os.environ.get('XMPP_DOMAIN', 'ut4.pick.haus')
RAW = (os.environ.get('XMPP_RAW_HOST', '127.0.0.1'), int(os.environ.get('XMPP_RAW_PORT', '1711')))
WS = (os.environ.get('XMPP_WS_HOST', '127.0.0.1'), int(os.environ.get('XMPP_WS_PORT', '5280')))

class Conn:
    def __init__(s, mode): s.mode, s.buf, s.sock = mode, '', None
    def connect(s):
        if s.mode == 'raw':
            s.sock = socket.create_connection(RAW, timeout=5)
        else:
            s.sock = socket.create_connection(WS, timeout=5)
            key = base64.b64encode(os.urandom(16)).decode()
            s.sock.sendall(('GET / HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Protocol: xmpp\r\n\r\n' % key).encode())
            h = b''
            while b'\r\n\r\n' not in h: h += s.sock.recv(1)
            s.http = h.decode(errors='replace').split('\r\n')[0]
    def send(s, x):
        if s.mode == 'raw': s.sock.sendall(x.encode()); return
        p = x.encode(); mask = os.urandom(4); n = len(p)
        hdr = bytes([0x81]) + (bytes([0x80 | n]) if n < 126 else bytes([0x80 | 126]) + struct.pack('>H', n)) + mask
        s.sock.sendall(hdr + bytes(b ^ mask[i % 4] for i, b in enumerate(p)))
    def _readn(s, n):
        d = b''
        while len(d) < n:
            c = s.sock.recv(n - len(d))
            if not c: raise EOFError
            d += c
        return d
    def recv(s, t=1.5):
        r = s._recv(t)
        try: s._pings()
        except Exception: pass
        return r
    def _recv(s, t=1.5):
        s.sock.settimeout(t)
        try:
            if s.mode == 'raw':
                d = s.sock.recv(65536)
                if not d: s.buf += ''; return True and 'EOF'
                s.buf += d.decode(errors='replace')
            else:
                while True:
                    b0, b1 = s._readn(2); n = b1 & 0x7f
                    if n == 126: n = struct.unpack('>H', s._readn(2))[0]
                    elif n == 127: n = struct.unpack('>Q', s._readn(8))[0]
                    p = s._readn(n)
                    if b0 & 0xf == 8: return 'EOF'
                    s.buf += p.decode(errors='replace'); s.sock.settimeout(0.3)
        except (socket.timeout, TimeoutError): pass
        except (EOFError, ConnectionError, ssl.SSLError): return 'EOF'
    def _pings(s):
        for m in re.finditer(r"<iq[^>]*>\s*<ping", s.buf):
            tag = m.group(0)
            i = re.search(r"id=['\"]([^'\"]+)['\"]", tag)
            if i and tag not in getattr(s, '_answered', set()):
                s._answered = getattr(s, '_answered', set()) | {tag}
                s.send("<iq type='result' id='%s'/>" % i.group(1))
    def drain(s, t=1.0):
        end = time.time() + t
        while time.time() < end:
            if s.recv(0.3) == 'EOF': break
        out, s.buf = s.buf, ''; return out
    def wait(s, pat, t=4):
        end = time.time() + t
        while time.time() < end:
            if re.search(pat, s.buf, re.S): out, s.buf = s.buf, ''; return out
            if s.recv(0.3) == 'EOF': break
        return None
    def open_stream(s):
        if s.mode == 'raw': s.send("<?xml version='1.0'?><stream:stream to='%s' xmlns='jabber:client' xmlns:stream='http://etherx.jabber.org/streams' version='1.0'>" % HOST)
        else: s.send("<open xmlns='urn:ietf:params:xml:ns:xmpp-framing' to='%s' version='1.0'/>" % HOST)
        return s.wait(r'</stream:features>')
    def login(s, user, pw, starttls=True):
        s.connect(); f = s.open_stream(); s.features = f or ''
        if s.mode == 'raw':
            if 'starttls' in (f or ''):
                s.send("<starttls xmlns='urn:ietf:params:xml:ns:xmpp-tls'/>")
                if not s.wait('proceed'): return False
                ctx = ssl.create_default_context(); ctx.check_hostname = False; ctx.verify_mode = ssl.CERT_NONE
                s.sock = ctx.wrap_socket(s.sock, server_hostname=HOST); s.buf = ''
                f = s.open_stream(); s.features = f or ''
        s.send("<auth xmlns='urn:ietf:params:xml:ns:xmpp-sasl' mechanism='PLAIN'>%s</auth>" % base64.b64encode(('\0%s\0%s' % (user, pw)).encode()).decode())
        r = s.wait(r'<success|<failure', 6)
        if not r or '<success' not in r: return False
        s.open_stream()
        s.send("<iq type='set' id='b1'><bind xmlns='urn:ietf:params:xml:ns:xmpp-bind'><resource>t</resource></bind></iq>")
        if not s.wait(r"<jid>", 5): return False
        s.send("<iq type='set' id='s1'><session xmlns='urn:ietf:params:xml:ns:xmpp-session'/></iq>"); s.drain(0.5)
        return True
