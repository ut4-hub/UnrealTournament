#!/usr/bin/env bash
# run_clients.sh <outbase> <master-url> <secs> <rhiargs> <acct:wav:scriptfile[:old]> ...
# Starts real clients on the client host, 15 s apart. Work folders are on the big disk, nothing is copied,
# one login code per client goes through a mode-600 file (never a command line; the stock client cannot do
# that, see "old"). Host and addresses come from the environment:
#   CLIENT_SSH (user@host), HUB_ADDR (host:port of the hub), WORK (dir on the client host)
set -euo pipefail
OB=$1; MU=$2; SECS=$3; RHI=$4; shift 4
HERE=$(cd "$(dirname "$0")" && pwd); ROOT=$(cd "$HERE/.." && pwd)
H=${CLIENT_SSH:?set CLIENT_SSH}; WORK=${WORK:-/mnt/nvme/ut4/voice-run}; ADDR=${HUB_ADDR:?set HUB_ADDR}
AVAIL=$(ssh $H "awk '/MemAvailable/{print int(\$2/1048576)}' /proc/meminfo")
[ "$AVAIL" -ge 32 ] || { echo "only $AVAIL GB available, not starting"; exit 3; }
for spec in "$@"; do
  IFS=: read -r acct wav scr old <<<"$spec"
  D=$WORK/$OB-$acct
  ssh $H "rm -rf $D; mkdir -p $D"
  python3 "$HERE/mkcode.py" "$MU" "$ROOT/secrets" "$acct" | ssh $H "umask 177; cat > $D/code"
  SUBS="s|@HUB@|$ADDR|g"; while IFS== read -r k v; do SUBS="$SUBS;s|@ID_$k@|$v|g"; done < "$ROOT/secrets/ids.env"
  sed "$SUBS" "$scr" | ssh $H "cat > $D.script"
  ssh $H "cd $WORK && (MASTER=$MU RHIARGS='$RHI' ${old:+OLD_CLIENT=1 BIN=/mnt/nvme/ut4/clientfix59-pkg/Linux/UnrealTournament/Binaries/Linux/UnrealTournament} nohup ./vclient.sh $OB-$acct $SECS $D $ADDR $acct $wav $D.script >/dev/null 2>&1 &)"
  sleep 15
done
