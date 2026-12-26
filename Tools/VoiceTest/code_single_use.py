#!/usr/bin/env python3
"""A one-time login code must work once and then be dead. Usage: code_single_use.py <master url> <secrets dir> <account>
The code is held in memory only (never printed, never on a command line)."""
import sys, json, base64, urllib.request, urllib.parse, urllib.error, subprocess, os
base, sec, acct = sys.argv[1].rstrip('/'), sys.argv[2], sys.argv[3]
code = subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'mkcode.py'), base, sec, acct], capture_output=True, text=True, check=True).stdout
cl = base64.b64encode(b"1252412dc7704a9690f6ea4611bc81ee:2ca0c925b4674852bff92b26f8322434").decode()
def use():
    r = urllib.request.Request(base + '/account/api/oauth/token', data=urllib.parse.urlencode({'grant_type': 'exchange_code', 'exchange_code': code}).encode(), headers={'Authorization': 'Basic ' + cl}, method='POST')
    try:
        return urllib.request.urlopen(r, timeout=15).status
    except urllib.error.HTTPError as e:
        return e.code
a, b = use(), use()
print('first use', a, 'second use', b)
sys.exit(0 if a == 200 and b != 200 else 1)
