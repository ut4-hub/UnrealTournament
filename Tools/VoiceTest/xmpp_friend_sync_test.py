#!/usr/bin/env python3
"""End-to-end: master friend actions (REST) -> ejabberd rosters -> presence and chat. No admin call is made by the
test itself. Usage: xmpp_friend_sync_test.py <master url> <secrets dir>. Tokens are never printed."""
import os, sys, json, time, base64, urllib.request, urllib.parse, urllib.error, subprocess
from xmpplib import Conn, HOST
base, sec = sys.argv[1].rstrip('/'), sys.argv[2]
CL = base64.b64encode(b"1252412dc7704a9690f6ea4611bc81ee:2ca0c925b4674852bff92b26f8322434").decode()
def call(m, path, tok=None, data=None):
    h = {'Authorization': ('Basic ' + CL) if tok is None else 'bearer ' + tok}
    body = urllib.parse.urlencode(data).encode() if data else None
    r = urllib.request.Request(base + path, data=body, method=m, headers=h)
    try:
        with urllib.request.urlopen(r, timeout=15) as f: return f.status, f.read().decode()
    except urllib.error.HTTPError as e: return e.code, e.read().decode()
T = {}
for n in ('vta', 'vtb', 'vtc', 'vtd', 'vte'):
    st, b = call('POST', '/account/api/oauth/token', None, {'grant_type': 'password', 'username': n, 'password': open(f'{sec}/{n}.h2').read()})
    j = json.loads(b); T[n] = {'id': j['account_id'], 'token': j['access_token']}
res = []
def check(name, cond, extra=''):
    print(('PASS ' if cond else 'FAIL ') + name + ((' :: ' + extra) if (extra and not cond) else '')); res.append(bool(cond))
def rest(n, m, path): return call(m, path, T[n]['token'])
def friends_of(n): return json.loads(rest(n, 'GET', f"/friends/api/public/friends/{T[n]['id']}?includePending=true")[1])
def reset():
    for n in T:
        for x in friends_of(n): rest(n, 'DELETE', f"/friends/api/public/friends/{T[n]['id']}/{x['accountId']}")
        st, b = rest(n, 'GET', f"/friends/api/public/blocklist/{T[n]['id']}")
        for x in json.loads(b).get('blockedUsers', []): rest(n, 'DELETE', f"/friends/api/public/blocklist/{T[n]['id']}/{x}")
def pump(cs, secs):
    end = time.time() + secs
    while time.time() < end:
        for c in cs: c.recv(0.5)
def jid(n): return '%s@%s' % (T[n]['id'], HOST)
def befriend(a, b):
    rest(a, 'POST', f"/friends/api/public/friends/{T[a]['id']}/{T[b]['id']}"); rest(b, 'POST', f"/friends/api/public/friends/{T[b]['id']}/{T[a]['id']}")
def sees_presence(a, b, text, t=8):
    """b announces text; true if a receives it within t seconds"""
    a.drain(0.2); b.send('<presence><status>%s</status></presence>' % text)
    return a.wait(text, t) is not None
def delivers(a, b, text, t=3):
    b.drain(0.2); a.send("<message to='%s' type='chat'><body>%s</body></message>" % (b.me, text)); return b.wait(text, t) is not None
def login(n, mode):
    c = Conn(mode); ok = c.login(T[n]['id'], T[n]['token']); c.me = jid(n); return c, ok

for mode in ('ws', 'raw'):
    print('--- transport', mode)
    reset(); time.sleep(1)
    a, oka = login('vta', mode); b, okb = login('vtb', mode); c, okc = login('vtc', mode)
    check(mode + ': three players log in with their master tokens', oka and okb and okc)
    a.send('<presence/>'); b.send('<presence/>'); c.send('<presence/>'); time.sleep(0.5)
    check(mode + ': before any friendship nothing flows A->B', not sees_presence(b, a, 'stranger1', 3) and not delivers(a, b, 'nope1'))
    rest('vta', 'POST', f"/friends/api/public/friends/{T['vta']['id']}/{T['vtb']['id']}"); time.sleep(2)
    check(mode + ': a pending request alone gives no presence and no chat', not sees_presence(b, a, 'pending1', 3) and not delivers(a, b, 'nope2'))
    rest('vtb', 'POST', f"/friends/api/public/friends/{T['vtb']['id']}/{T['vta']['id']}"); time.sleep(2)
    a.send('<presence/>'); b.send('<presence/>'); time.sleep(0.5)
    check(mode + ': after accept, presence flows both ways', sees_presence(b, a, 'hub-A') and sees_presence(a, b, 'match-B'))
    check(mode + ': after accept, chat flows both ways', delivers(a, b, 'hello-b') and delivers(b, a, 'hello-a'))
    check(mode + ': a stranger still cannot reach A', not delivers(c, a, 'stranger-msg') and not sees_presence(a, c, 'c-presence', 3))
    # removal ends everything at once, open sessions
    rest('vtb', 'DELETE', f"/friends/api/public/friends/{T['vtb']['id']}/{T['vta']['id']}"); time.sleep(2)
    check(mode + ': after removal presence ends for an open session', not sees_presence(b, a, 'after-remove', 3))
    check(mode + ': after removal chat ends for an open session', not delivers(a, b, 'x-a-b') and not delivers(b, a, 'x-b-a'))
    # block
    befriend('vta', 'vtb'); time.sleep(2); a.send('<presence/>'); b.send('<presence/>'); time.sleep(0.5)
    check(mode + ': friends again', delivers(a, b, 'again'))
    rest('vta', 'POST', f"/friends/api/public/blocklist/{T['vta']['id']}/{T['vtb']['id']}"); time.sleep(2)
    check(mode + ': block ends chat and presence at once', not delivers(b, a, 'blocked-msg') and not delivers(a, b, 'blocker-msg') and not sees_presence(a, b, 'blocked-presence', 3))
    rest('vtb', 'POST', f"/friends/api/public/friends/{T['vtb']['id']}/{T['vta']['id']}"); time.sleep(2)
    check(mode + ': blocked player cannot get back in by asking again', not delivers(b, a, 'back-in') and not sees_presence(a, b, 'back-presence', 3))
    # missed push repaired by the periodic comparison
    reset(); time.sleep(1); befriend('vta', 'vtb'); time.sleep(2)
    subprocess.run(['ssh', os.environ['XMPP_SSH'], 'docker exec voice-xmpp ejabberdctl delete_rosteritem %s %s %s %s; docker exec voice-xmpp ejabberdctl delete_rosteritem %s %s %s %s' % (T['vta']['id'], HOST, T['vtb']['id'], HOST, T['vtb']['id'], HOST, T['vta']['id'], HOST)], capture_output=True)
    time.sleep(1); check(mode + ': (setup) roster entry lost, chat is down', not delivers(a, b, 'lost'))
    pump((a, b, c), 75)
    a.send('<presence/>'); b.send('<presence/>'); time.sleep(0.5)
    check(mode + ': the full comparison restores the lost roster entry within a few minutes', delivers(a, b, 'restored'))
    for u in (a, b, c):
        try: u.sock.close()
        except Exception: pass
    reset()
# info endpoint
st, b = rest('vta', 'GET', '/friends/api/public/xmpp'); j = json.loads(b) if st == 200 else {}
check('master tells the client the full chat address', st == 200 and j.get('enabled') is True and j.get('url', '').startswith('ws'), '%s %s' % (st, b[:100]))
st, b = call('GET', '/friends/api/public/xmpp', None); check('chat address needs a session', st in (401, 403))
print('RESULT', 'OK' if all(res) else 'FAIL', '%d/%d' % (sum(res), len(res)))
