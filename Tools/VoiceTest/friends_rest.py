#!/usr/bin/env python3
"""Black-box check of the master server friends REST API the game client uses (Part A).
Usage: friends_rest.py <master base url> <secrets dir>. Accounts vta..vte must exist; passwords are read from
<secrets>/<name>.h2 (sha512 hex of the password) and never printed."""
import sys, json, urllib.request, urllib.parse, urllib.error
base, sec = sys.argv[1].rstrip('/'), sys.argv[2]
CLIENT = __import__("base64").b64encode(b"1252412dc7704a9690f6ea4611bc81ee:2ca0c925b4674852bff92b26f8322434").decode()
def call(method, path, token=None, data=None, basic=False):
    h = {}
    if basic: h['Authorization'] = 'Basic ' + CLIENT
    elif token: h['Authorization'] = 'bearer ' + token
    body = urllib.parse.urlencode(data).encode() if data else None
    if body: h['Content-Type'] = 'application/x-www-form-urlencoded'
    r = urllib.request.Request(base + path, data=body, method=method, headers=h)
    try:
        with urllib.request.urlopen(r, timeout=15) as f: return f.status, f.read().decode()
    except urllib.error.HTTPError as e: return e.code, e.read().decode()
tok, ids = {}, {}
for n in ['vta','vtb','vtc','vtd','vte']:
    pw = open(f'{sec}/{n}.h2').read()
    st, b = call('POST', '/account/api/oauth/token', data={'grant_type':'password','username':n,'password':pw}, basic=True)
    assert st == 200, (n, st)
    j = json.loads(b); tok[n], ids[n] = j['access_token'], j['account_id']
fails = []
def check(name, cond, extra=''):
    print(('PASS ' if cond else 'FAIL ') + name + (' ' + extra if extra and not cond else ''))
    if not cond: fails.append(name)
def friends(n): 
    st, b = call('GET', f'/friends/api/public/friends/{ids[n]}?includePending=true', tok[n]); return st, (json.loads(b) if st == 200 else b)
def find(lst, other): return [x for x in lst if x['accountId'] == ids[other]]
# clean start
for n in ['vta','vtb','vtc','vtd','vte']:
    st, l = friends(n)
    for x in (l if st == 200 else []): call('DELETE', f"/friends/api/public/friends/{ids[n]}/{x['accountId']}", tok[n])
    st, b = call('GET', f'/friends/api/public/blocklist/{ids[n]}', tok[n])
    for x in (json.loads(b) if st == 200 else []): call('DELETE', f'/friends/api/public/blocklist/{ids[n]}/{x}', tok[n])
st, _ = call('POST', f"/friends/api/public/friends/{ids['vta']}/{ids['vtb']}", tok['vta']); check('A invites B', st in (200,204), str(st))
r = find(friends('vta')[1], 'vtb'); check('A sees PENDING OUTBOUND', r and r[0]['status']=='PENDING' and r[0]['direction']=='OUTBOUND', str(r))
r = find(friends('vtb')[1], 'vta'); check('B sees PENDING INBOUND', r and r[0]['status']=='PENDING' and r[0]['direction']=='INBOUND', str(r))
r = find(friends('vtc')[1], 'vta'); check('stranger C sees nothing of A', not r)
st, _ = call('POST', f"/friends/api/public/friends/{ids['vtb']}/{ids['vta']}", tok['vtb']); check('B accepts', st in (200,204), str(st))
for a,b in (('vta','vtb'),('vtb','vta')):
    r = find(friends(a)[1], b); check(f'{a} sees {b} ACCEPTED', r and r[0]['status']=='ACCEPTED', str(r))
st, b = call('GET', '/account/api/public/account?' + urllib.parse.urlencode([('accountId', ids['vtb']), ('accountId', ids['vtc'])]), tok['vta'])
names = {x['id']: x['displayName'] for x in json.loads(b)} if st == 200 else {}
check('names of non-friends resolve in batch', names.get(ids['vtb'])=='vtb' and names.get(ids['vtc'])=='vtc', f'{st} {names}')
# block: E blocked by A; E tries to befriend A
st, _ = call('POST', f"/friends/api/public/blocklist/{ids['vta']}/{ids['vte']}", tok['vta']); check('A blocks E', st in (200,204), str(st))
st, b = call('GET', f"/friends/api/public/blocklist/{ids['vta']}", tok['vta']); check('A blocklist lists E', st==200 and ids['vte'] in json.loads(b)['blockedUsers'], f'{st} {b[:80]}')
st, _ = call('POST', f"/friends/api/public/friends/{ids['vte']}/{ids['vta']}", tok['vte'])
r = find(friends('vta')[1], 'vte'); check('blocked E cannot create a request visible to A', not r, f'status={st} {r}')
# remove
st, _ = call('DELETE', f"/friends/api/public/friends/{ids['vta']}/{ids['vtb']}", tok['vta']); check('A removes B', st in (200,204), str(st))
check('removal is mutual', not find(friends('vtb')[1], 'vta') and not find(friends('vta')[1], 'vtb'))
# another user cannot read or change someone else's list
st, _ = call('GET', f"/friends/api/public/friends/{ids['vta']}?includePending=true", tok['vtd']); check('D cannot read A friends list', st in (401,403,404), str(st))
st, _ = call('POST', f"/friends/api/public/friends/{ids['vta']}/{ids['vtd']}", tok['vtd']); check('D cannot act as A', st in (401,403,404), str(st))
st, b = call('GET', '/account/api/public/account/displayName/vtc', tok['vta'])
j = json.loads(b) if st == 200 else {}
check('lookup by exact display name', st == 200 and j.get('id') == ids['vtc'] and j.get('displayName') == 'vtc', f'{st} {b[:100]}')
st, b = call('GET', '/account/api/public/account/displayName/nobody_here_zz', tok['vta']); check('unknown display name is 404', st == 404, str(st))
st, b = call('GET', '/account/api/public/account/displayName/vtc'); check('lookup needs a session', st in (401, 403), str(st))
st, _ = call('POST', f"/friends/api/public/friends/{ids['vta']}/{ids['vta']}", tok['vta']); check('request to self creates nothing', not find(friends('vta')[1], 'vta'))
call('POST', f"/friends/api/public/friends/{ids['vta']}/{ids['vtb']}", tok['vta']); call('POST', f"/friends/api/public/friends/{ids['vta']}/{ids['vtb']}", tok['vta'])
check('repeated request makes one row', len(find(friends('vta')[1], 'vtb')) == 1, str(find(friends('vta')[1], 'vtb')))
call('DELETE', f"/friends/api/public/friends/{ids['vta']}/{ids['vtb']}", tok['vta'])
print('RESULT', 'FAIL' if fails else 'OK', fails)
sys.exit(1 if fails else 0)
