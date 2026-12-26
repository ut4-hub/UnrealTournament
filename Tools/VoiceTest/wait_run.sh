#!/usr/bin/env bash
# waits until the client host has 32 GB available, then runs run_clients.sh with the same arguments
until m=$(ssh "$CLIENT_SSH" "awk '/MemAvailable/{print int(\$2/1048576)}' /proc/meminfo"); [ "$m" -ge 32 ]; do sleep 20; done
exec "$(dirname "$0")/run_clients.sh" "$@"
