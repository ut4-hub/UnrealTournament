#!/usr/bin/env bash
# Release test: the SHIPPED server image started through its own start script, with no driver setting from this test
# must start with the voice rule driver as game net driver. Fails when the "ok=1" line is missing.
# env: CONFIG_INI (optional: a loose Engine.ini to use instead of the pak's config, to test a config before a re-cook)
# env: ENTRYPOINT_FILE (optional: try a new start script on an old image before the new image exists)
# env: IMAGE (server image), SERVER_BIN (optional exe to mount over the image's one), PORT (default 17900)
# One server, memory capped at 4 GB, the master name blocked inside the container. Uses only the container it creates.
set -u
IMAGE=${IMAGE:?set IMAGE}; PORT=${PORT:-17900}; NAME=voice-reltest-$$
BLOCK=${BLOCK_HOST:?set BLOCK_HOST (the live master name, blocked inside the container)}
# The image is started through its OWN start script (what ships), with no driver setting from here.
# DIRECT=1 only for debugging: starts the binary directly (then EXTRA_ARGS and CONFIG_INI apply).
if [ "${DIRECT:-}" = 1 ]; then
docker run -d --name "$NAME" --memory 4g --memory-swap 4g --cpus 2 -u 1000:1000 --network host \
  --add-host "$BLOCK":127.0.0.1 --tmpfs /server/UnrealTournament/Saved:uid=1000,gid=1000,mode=755,size=1g \
  ${SERVER_BIN:+-v "$SERVER_BIN":/server/UnrealTournament/Binaries/Linux/UnrealTournamentServer:ro} \
  ${CONFIG_INI:+-v "$CONFIG_INI":/cfg-engine.ini:ro} --entrypoint bash "$IMAGE" -c "cd /server && { [ ! -f /cfg-engine.ini ] || { mkdir -p UnrealTournament/Saved/Config/LinuxServer && cp /cfg-engine.ini UnrealTournament/Saved/Config/LinuxServer/Engine.ini; }; } && exec ./UnrealTournament/Binaries/Linux/UnrealTournamentServer UnrealTournament '/Game/RestrictedAssets/Maps/DM-Outpost23?Game=/Script/UnrealTournament.UTTeamDMGameMode?ForceNoBots=1' -port=$PORT -log -stdout -NoLogTimes -unattended -nosound -nowrite ${EXTRA_ARGS:-}" >/dev/null || { echo "FAIL: cannot start"; exit 2; }
else
docker run -d --name "$NAME" --memory 4g --memory-swap 4g --cpus 2 -u 1000:1000 --network host \
  --add-host "$BLOCK":127.0.0.1 --tmpfs /server/UnrealTournament/Saved:uid=1000,gid=1000,mode=755,size=1g \
  ${SERVER_BIN:+-v "$SERVER_BIN":/server/UnrealTournament/Binaries/Linux/UnrealTournamentServer:ro} \
  ${ENTRYPOINT_FILE:+-v "$ENTRYPOINT_FILE":/entrypoint.sh:ro} \
  -e PORT=$PORT -e BEACON_PORT=$((PORT+1)) -e MAP=DM-Outpost23 -e GAME_MODE=/Script/UnrealTournament.UTTeamDMGameMode -e BOT_FILL=0 \
  "$IMAGE" >/dev/null || { echo "FAIL: cannot start"; exit 2; }
fi
RC=1
for i in $(seq 1 ${MAXWAIT_STEPS:-200}); do   # 3 s steps; a loaded host needs minutes to load the map
  sleep 3
  LOG=$(docker logs "$NAME" 2>&1)
  if grep -q "VoiceRelay: the voice rule driver listens (ok=1)" <<<"$LOG"; then RC=0; break; fi
  if ! docker ps -q --filter "name=$NAME" | grep -q .; then break; fi
  grep -q "LogLoad: Game class is" <<<"$LOG" && [ $i -gt 15 ] && sleep 5 && LOG=$(docker logs "$NAME" 2>&1) && { grep -q "VoiceRelay: the voice rule driver listens (ok=1)" <<<"$LOG" && RC=0; break; }
done
echo "--- relevant lines"; docker logs "$NAME" 2>&1 | grep -E "VoiceRelay|VOICE DISABLED|GameNetDriver|Game class is" | head -5 | cut -c1-200
[ $RC = 0 ] || { echo "--- last log lines"; docker logs "$NAME" 2>&1 | tail -12 | cut -c1-200; }
docker rm -f "$NAME" >/dev/null 2>&1
[ $RC = 0 ] && echo "PASS: rule driver listens with the shipped start script and paks" || echo "FAIL: ok=1 line missing, the shipped image does not start the rule driver"
exit $RC
