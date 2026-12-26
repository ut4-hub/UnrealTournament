#!/usr/bin/env python3
"""Print an exchange code for a throwaway test account (to be piped into a file, never into a command line).
Usage: mkcode.py <master url> <secrets dir> <account>"""
import sys, json, base64, urllib.request, urllib.parse
base, sec, acct = sys.argv[1].rstrip('/'), sys.argv[2], sys.argv[3]
cl = base64.b64encode(b"1252412dc7704a9690f6ea4611bc81ee:2ca0c925b4674852bff92b26f8322434").decode()
def post(path, data, hdr):
    r = urllib.request.Request(base + path, data=urllib.parse.urlencode(data).encode(), headers=hdr, method='POST')
    return json.load(urllib.request.urlopen(r, timeout=15))
tok = post('/account/api/oauth/token', {'grant_type': 'password', 'username': acct, 'password': open(f'{sec}/{acct}.h2').read()}, {'Authorization': 'Basic ' + cl})['access_token']
r = urllib.request.Request(base + '/account/api/oauth/exchange', headers={'Authorization': 'bearer ' + tok})
sys.stdout.write(json.load(urllib.request.urlopen(r, timeout=15))['code'])
