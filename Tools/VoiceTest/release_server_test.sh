#!/usr/bin/env bash
# Release test: the PACKAGED server (image content + paks, no config written, no command-line driver override)
# must start with the voice rule driver as game net driver. Fails when the "ok=1" line is missing.
# env: CONFIG_INI (optional: a loose Engine.ini to use instead of the pak's config, to test a config before a re-cook)
# env: IMAGE (server image), SERVER_BIN (optional exe to mount over the image's one), PORT (default 17900)
# One server, memory capped at 4 GB, the master name blocked inside the container. Uses only the container it creates.
set -u
IMAGE=${IMAGE:?set IMAGE}; PORT=${PORT:-17900}; NAME=voice-reltest-$$
BLOCK=${BLOCK_HOST:?set BLOCK_HOST (the live master name, blocked inside the container)}
docker run -d --name "$NAME" --memory 4g --memory-swap 4g --cpus 2 -u 1000:1000 --network host \
  --add-host "$BLOCK":127.0.0.1 --tmpfs /server/UnrealTournament/Saved:uid=1000,gid=1000,mode=755,size=1g \
  ${SERVER_BIN:+-v "$SERVER_BIN":/server/UnrealTournament/Binaries/Linux/UnrealTournamentServer:ro} \
  ${CONFIG_INI:+-v "$CONFIG_INI":/cfg-engine.ini:ro} -e EXTRA_ARGS="${EXTRA_ARGS:-}" --entrypoint bash "$IMAGE" -c "cd /server && { [ ! -f /cfg-engine.ini ] || { mkdir -p UnrealTournament/Saved/Config/LinuxServer && cp /cfg-engine.ini UnrealTournament/Saved/Config/LinuxServer/Engine.ini; }; } && exec ./UnrealTournament/Binaries/Linux/UnrealTournamentServer UnrealTournament '/Game/RestrictedAssets/Maps/DM-Outpost23?Game=/Script/UnrealTournament.UTTeamDMGameMode?ForceNoBots=1' -port=$PORT -log -stdout -NoLogTimes -unattended -nosound -nowrite ${EXTRA_ARGS:-}" >/dev/null || { echo "FAIL: cannot start"; exit 2; }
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
[ $RC = 0 ] && echo "PASS: rule driver listens with the packaged config" || echo "FAIL: ok=1 line missing, the packaged config does not select the rule driver"
exit $RC
