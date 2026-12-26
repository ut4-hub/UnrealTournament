#!/usr/bin/env python3
"""Write {name: {id, token}} JSON to stdout for the throwaway test accounts (pipe into a mode-600 file)."""
import sys, json, base64, urllib.request, urllib.parse
base, sec = sys.argv[1].rstrip('/'), sys.argv[2]
cl = base64.b64encode(b"1252412dc7704a9690f6ea4611bc81ee:2ca0c925b4674852bff92b26f8322434").decode()
out = {}
for n in ('vta', 'vtb', 'vtc', 'vtd', 'vte'):
    r = urllib.request.Request(base + '/account/api/oauth/token', data=urllib.parse.urlencode({'grant_type': 'password', 'username': n, 'password': open(f'{sec}/{n}.h2').read()}).encode(), headers={'Authorization': 'Basic ' + cl}, method='POST')
    j = json.load(urllib.request.urlopen(r, timeout=15)); out[n] = {'id': j['account_id'], 'token': j['access_token']}
json.dump(out, sys.stdout)
