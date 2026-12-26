#!/usr/bin/env python3
"""Server-side proof for the private ejabberd (stdlib only). Runs inside the ejabberd container's network namespace.
Reads /t/tokens.json {name: {id, token}} and the service secret from env XMPP_SYNC_SECRET. Never prints tokens."""
import os, sys, json, socket, ssl, base64, time, re, struct, urllib.request, urllib.error, hashlib, random
HOST = 'ut4.pick.haus'
T = json.load(open('/t/tokens.json'))
SYNC = os.environ.get('XMPP_SYNC_SECRET', '')
res = []
def check(name, cond, extra=''):
    print(('PASS ' if cond else 'FAIL ') + name + ((' :: ' + extra) if (extra and not cond) else '')); res.append(bool(cond))

class Conn:
    def __init__(s, mode): s.mode, s.buf, s.sock = mode, '', None
    def connect(s):
        if s.mode == 'raw':
            s.sock = socket.create_connection(('127.0.0.1', 1711), timeout=5)
        else:
            s.sock = socket.create_connection(('127.0.0.1', 5280), timeout=5)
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
def jid(n): return '%s@%s' % (T[n]['id'], HOST)
def login(n, mode, user=None, pw=None):
    c = Conn(mode); ok = c.login(user or T[n]['id'], pw or T[n]['token']); return c, ok
def api(cmd, args, user='ut4sync', pw=None):
    pw = SYNC if pw is None else pw
    r = urllib.request.Request('http://127.0.0.1:5281/api/' + cmd, data=json.dumps(args).encode(), method='POST',
        headers={'Content-Type': 'application/json', 'Authorization': 'Basic ' + base64.b64encode(('%s@%s:%s' % (user, HOST, pw)).encode()).decode()})
    try:
        with urllib.request.urlopen(r, timeout=8) as f: return f.status, f.read().decode()
    except urllib.error.HTTPError as e: return e.code, e.read().decode()
    except Exception as e: return 0, str(e)
def friend(a, b, on=True):
    for x, y in ((a, b), (b, a)):
        if on: r = api('add_rosteritem', {'localuser': T[x]['id'], 'localhost': HOST, 'user': T[y]['id'], 'host': HOST, 'nick': y, 'groups': ['Friends'], 'subs': 'both'})
        else: r = api('delete_rosteritem', {'localuser': T[x]['id'], 'localhost': HOST, 'user': T[y]['id'], 'host': HOST})
        if r[0] != 200: print('  (api %s -> %s %s)' % ('add' if on else 'delete', r[0], r[1][:150]))

for mode in ('raw', 'ws'):
    print('--- transport', mode)
    if mode == 'raw':
        c = Conn('raw'); c.connect(); f = c.open_stream() or ''
        check('raw: no SASL offered before STARTTLS', 'mechanism' not in f and 'starttls' in f and '<required' in f, f[:200])
        c.sock.close()
    a, ok = login('vta', mode); check(mode + ': own token + own id logs in', ok)
    b, ok2 = login('vtb', mode); check(mode + ': second user logs in', ok2)
    x, okx = login('vtb', mode, user=T['vta']['id']); check(mode + ': B token with A id is refused', not okx)
    x, okx = login('vtb', mode, user='vtb'); check(mode + ': display name as JID is refused', not okx)
    x, okx = login('vta', mode, pw='x' * 40); check(mode + ': garbage token is refused', not okx)
    x, okx = login('vta', mode, user='ut4sync', pw=SYNC); check(mode + ': service account cannot be a chat client', not okx)
    c, okc = login('vtc', mode); d, okd = login('vtd', mode)
    for u in (a, b, c, d): u.drain(0.5)
    # strangers
    c.send("<message to='%s' type='chat' id='m1'><body>hello stranger</body></message>" % jid('vta')); got = a.drain(1.5)
    check(mode + ': message from a stranger is not delivered', 'hello stranger' not in got, got[:200])
    c.send("<presence to='%s' type='subscribe'/>" % jid('vta')); got = a.drain(1.5)
    check(mode + ': subscribe request from a stranger is not delivered', 'subscribe' not in got, got[:200])
    a.send("<message to='%s' type='chat' id='m2'><body>hi unfriended</body></message>" % jid('vtb')); got = b.drain(1.5)
    check(mode + ': message to a non-friend is not delivered', 'hi unfriended' not in got, got[:200])
    # presence probe by a stranger
    d.send("<presence to='%s' type='probe'/>" % jid('vta')); got = d.drain(1.5)
    check(mode + ': presence of A is not given to a stranger', "from='%s" % jid('vta') not in got and 'from="%s' % jid('vta') not in got, got[:200])
    # roster push by the master
    friend('vta', 'vtb', True); time.sleep(1)
    a.send('<presence><status>in hub</status></presence>'); b.send('<presence><status>in match</status></presence>')
    ga = a.drain(2); gb = b.drain(2)
    check(mode + ': friends see each other\'s presence after the master pushed the roster', 'in match' in ga and 'in hub' in gb, (ga + '||' + gb)[:300])
    a.send("<message to='%s' type='chat' id='m3'><body>hi friend</body></message>" % jid('vtb')); got = b.drain(1.5)
    check(mode + ': friend message is delivered', 'hi friend' in got, got[:200])
    c.send("<message to='%s' type='chat' id='m4'><body>still a stranger</body></message>" % jid('vtb')); got = b.drain(1.5)
    check(mode + ': stranger still cannot message B', 'still a stranger' not in got)
    # removal/block: roster item removed -> presence ends, messages stop
    friend('vta', 'vtb', False); time.sleep(1)
    gb = b.drain(2); ga = a.drain(0.5)
    check(mode + ': after removal B sees A as unavailable or gets a roster removal', ('unavailable' in gb) or ('subscription=\'remove\'' in gb) or ('subscription="remove"' in gb), gb[:300])
    a.send("<message to='%s' type='chat' id='m5'><body>after removal</body></message>" % jid('vtb')); got = b.drain(1.5)
    check(mode + ': message after removal is not delivered (open session)', 'after removal' not in got, got[:200])
    a.send('<presence><status>secret place</status></presence>'); got = b.drain(1.5)
    check(mode + ': presence updates after removal do not reach B', 'secret place' not in got, got[:200])
    for u in (a, b, c, d):
        try: u.sock.close()
        except Exception: pass
    time.sleep(1)

print('--- feature surface')
a, _ = login('vta', 'raw')
a.send("<iq type='set' id='r1'><query xmlns='jabber:iq:register'><username>x</username><password>y</password></query></iq>"); g = a.drain(1.5)
check('in-band registration is refused', "type='result'" not in g.split("id='r1'")[-1][:80] if "id='r1'" in g else True, g[:200])
a.send("<iq type='get' id='d1' to='%s'><query xmlns='http://jabber.org/protocol/disco#items'/></iq>" % HOST); g = a.drain(1.5)
check('no MUC / upload / search / pubsub service is advertised', not re.search(r'conference\.|upload\.|search\.|pubsub\.|proxy\.|vjud\.', g), g[:300])
a.sock.close()
s5269 = socket.socket(); s5269.settimeout(1)
check('s2s port 5269 is not listening', s5269.connect_ex(('127.0.0.1', 5269)) != 0)
# admin api
st, _ = api('status', {}, pw='wrong'); check('admin API refuses a wrong secret', st in (401, 403), str(st))
st, _ = api('status', {}, user='x'); check('admin API refuses another user', st in (401, 403), str(st))
st, b2 = api('status', {}); check('admin API accepts the service secret for allowed commands', st == 200, '%s %s' % (st, b2[:80]))
st, b2 = api('stop', {}); check('admin API refuses commands outside the allow list (stop)', st in (401, 403), '%s %s' % (st, b2[:80]))
st, b2 = api('register', {'user': 'zz', 'host': HOST, 'password': 'x'}); check('admin API refuses register', st in (401, 403), '%s' % st)
print('RESULT', 'OK' if all(res) else 'FAIL', '%d/%d' % (sum(res), len(res)))
