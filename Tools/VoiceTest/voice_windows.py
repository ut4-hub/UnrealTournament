#!/usr/bin/env python3
"""voice_windows.py name=log ... : for each client print the time windows with VoiceTX/VoiceRX traffic and the byte totals."""
import re, sys
def hms(l):
    m = re.match(r"\[\d{4}\.\d\d\.\d\d-(\d\d)\.(\d\d)\.(\d\d)", l)
    return int(m[1])*3600+int(m[2])*60+int(m[3]) if m else None
for arg in sys.argv[1:]:
    n, p = arg.split("=", 1)
    out = {}
    for l in open(p, errors="replace"):
        m = re.search(r"Voice(TX|RX): (\d+) packets, (\d+) bytes", l)
        if m:
            t = hms(l); d = out.setdefault(m[1], [])
            if d and t - d[-1][1] <= 2: d[-1][1] = t; d[-1][2] += int(m[2]); d[-1][3] += int(m[3])
            else: d.append([t, t, int(m[2]), int(m[3])])
    f = lambda t: "%02d:%02d:%02d" % (t//3600, t//60 % 60, t % 60)
    print(n, {k: [(f(a), f(b), pk, by) for a, b, pk, by in v] for k, v in out.items()} or "no voice traffic")
