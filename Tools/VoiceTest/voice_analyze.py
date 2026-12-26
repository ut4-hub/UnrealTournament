#!/usr/bin/env python3
"""Summarise client logs of a voice test.
usage: voice_analyze.py name=path/to/stdout.log ...
Prints, per client: VoiceTX/VoiceRX totals per interval, VOICETEST lines (steps, dumps), and drops/disconnects."""
import re, sys
for arg in sys.argv[1:]:
    name, path = arg.split("=", 1)
    tx = rx = txb = rxb = 0
    peak_rx = 0
    lines = []
    bad = []
    for l in open(path, errors="replace"):
        m = re.search(r"VoiceTX: (\d+) packets, (\d+) bytes", l)
        if m: tx += int(m[1]); txb += int(m[2])
        m = re.search(r"VoiceRX: (\d+) packets, (\d+) bytes", l)
        if m:
            rx += int(m[1]); rxb += int(m[2]); peak_rx = max(peak_rx, int(m[2]))
        if "VOICETEST" in l: lines.append(re.sub(r"^\[[^\]]*\]\[[^\]]*\]", "", l.strip()))
        if re.search(r"ConnectionLost|ConnectionTimeout|Connection TIMED OUT|NetworkFailure|Fatal error|Assertion failed", l): bad.append(l.strip()[:200])
    print(f"== {name}: TX {tx} packets {txb} bytes, RX {rx} packets {rxb} bytes (max RX bytes/s {peak_rx})")
    for l in lines: print("  ", l[:300])
    for b in bad[:5]: print("   BAD:", b)
