#!/usr/bin/env bash
# A release binary must not contain the test-only code. Usage: check_no_test_code.sh <binary> [--expect-present]
# (TCHAR is 16 bit on Linux, so both 8 and 16 bit strings are searched)
# --expect-present is the positive control (run it once on a test build to prove the check can see the markers).
BIN=${1:?}; MODE=${2:-}
MARKERS='VoiceTestWav|ut\.VoiceTest|ut\.SocialTest|AuthCodeFile|UT_SOCIAL_TEST'
FOUND=$( { strings -a "$BIN"; strings -a -e l "$BIN"; } | grep -E "$MARKERS" | sort -u | head -8)
if [ "$MODE" = "--expect-present" ]; then
  [ -n "$FOUND" ] && { echo "CONTROL OK: markers visible in this test build"; exit 0; } || { echo "CONTROL FAIL: no markers, the check is blind"; exit 2; }
fi
[ -z "$FOUND" ] && { echo "PASS: no test markers in $BIN"; exit 0; }
echo "FAIL: test code present:"; echo "$FOUND"; exit 1
