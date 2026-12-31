#!/bin/bash
# Exports tests/server_runtime/ as a dedicated server with the Docker option, builds the image through the export,
# starts it, and checks what a game server owner relies on: live logs, user, read-only file system, environment
# settings, health check, stop with SIGTERM.
# usage: run_test.sh EDITOR SERVER_TEMPLATE        (needs a running Docker or Podman; set DOCKER=podman to use Podman)
EDITOR_BIN=${1:?path to the editor binary}
TEMPLATE=${2:?path to the server export template (release, linux)}
DOCKER=${DOCKER:-docker}
DIR=$(cd "$(dirname "$0")/../server_runtime" && pwd)
OUT=$(mktemp -d)
FAIL=0
IMAGE="gn-docker-test:$$"
NAME="gn-docker-test-$$"
check() { # name, command that must succeed
	if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; FAIL=1; fi
}
cleanup() {
	$DOCKER rm -f "$NAME" > /dev/null 2>&1
	$DOCKER volume rm -f "$NAME-data" > /dev/null 2>&1
	$DOCKER rmi -f "$IMAGE" > /dev/null 2>&1
}
trap cleanup EXIT

PROJECT="$OUT/project"
mkdir -p "$PROJECT"
cp "$DIR"/project.godot "$DIR"/main.tscn "$DIR"/main.gd "$PROJECT"/
cat > "$PROJECT/export_presets.cfg" << PRESET
[preset.0]

name="server"
platform="Linux"
runnable=false
dedicated_server=true
export_filter="all_resources"
export_path=""

[preset.0.options]

custom_template/release="$TEMPLATE"
binary_format/architecture="x86_64"
godot_noa/server_docker=2
godot_noa/server_docker_image="$IMAGE"
godot_noa/server_docker_ports="7777/udp, 8080/tcp"
PRESET

"$EDITOR_BIN" --headless --path "$PROJECT" --import > "$OUT/import.log" 2>&1

# 0. A preset saved before the Docker option existed (no godot_noa/server_docker lines) must not get new files.
cp "$PROJECT/export_presets.cfg" "$OUT/presets_docker.cfg"
# (customized filter: that is the mode in which the example files are written)
grep -v '^godot_noa/server_docker' "$OUT/presets_docker.cfg" | sed 's/^export_filter=.*/export_filter="customized"/' > "$PROJECT/export_presets.cfg"
mkdir -p "$OUT/old"
"$EDITOR_BIN" --headless --path "$PROJECT" --export-release server "$OUT/old/game.x86_64" > "$OUT/old.log" 2>&1
check "old preset: program and pack are exported" "[ -f '$OUT/old/game.x86_64' ] && [ -f '$OUT/old/game.pck' ]"
check "old preset: no .dockerignore" "[ ! -e '$OUT/old/.dockerignore' ]"
check "old preset: no compose file" "[ ! -e '$OUT/old/docker-compose.yml' ]"
check "old preset: example Dockerfile is the old one" "grep -q 'debian:stable-slim' '$OUT/old/Dockerfile'"
check "old preset: no image was built" "! grep -q 'was built with' '$OUT/old.log'"
cp "$OUT/presets_docker.cfg" "$PROJECT/export_presets.cfg"

mkdir -p "$OUT/export"
"$EDITOR_BIN" --headless --path "$PROJECT" --export-release server "$OUT/export/game.x86_64" > "$OUT/export.log" 2>&1

# 1. Files.
for f in Dockerfile .dockerignore docker-compose.yml server.cfg game.x86_64 game.pck; do
	check "export wrote $f" "[ -f '$OUT/export/$f' ]"
done
check "Dockerfile has the ports" "grep -q 'EXPOSE 7777/udp 8080/tcp' '$OUT/export/Dockerfile'"
check "Dockerfile has no RUN step" "! grep -q '^RUN ' '$OUT/export/Dockerfile'"
check ".dockerignore keeps server.cfg out" "grep -qx 'server.cfg' '$OUT/export/.dockerignore'"
check "export log says the image was built" "grep -q 'Image $IMAGE was built with' '$OUT/export.log'"

# 2. Image.
check "image exists" "$DOCKER image inspect '$IMAGE' > /dev/null 2>&1"
SIZE=$($DOCKER image inspect "$IMAGE" --format '{{.Size}}' 2> /dev/null || echo 0)
echo "info image size: $((SIZE / 1024 / 1024)) MB (program $(($(stat -c %s "$OUT/export/game.x86_64") / 1024 / 1024)) MB)"
check "image holds no server.cfg" "! $DOCKER run --rm --entrypoint /bin/sh '$IMAGE' -c 'test -e /app/server.cfg' 2> /dev/null"
check "image user is not root" "[ \"\$($DOCKER image inspect '$IMAGE' --format '{{.Config.User}}')\" = '10001:10001' ]"

# 3. Run: read-only, volume, environment.
$DOCKER run -d --name "$NAME" --read-only --tmpfs /tmp -v "$NAME-data:/data" -e SERVER_MAX_PLAYERS=9 \
	--health-interval=3s --health-timeout=3s --health-retries=2 --health-start-period=2s "$IMAGE" > /dev/null
sleep 5
LOGS=$($DOCKER logs "$NAME" 2>&1)
check "logs are live (stdout is not held back)" "echo \"\$LOGS\" | grep -q 'TEST running=true'"
check "environment setting reaches the game" "echo \"\$LOGS\" | grep -q 'TEST max_players=9 from environment'"
check "port from the image default" "echo \"\$LOGS\" | grep -q 'TEST port=7777 from environment'"
check "process runs as 10001" "[ \"\$($DOCKER exec '$NAME' id -u 2> /dev/null)\" = '10001' ]"
check "program folder is read-only" "! $DOCKER exec '$NAME' touch /app/x 2> /dev/null"
check "/data is writable" "$DOCKER exec '$NAME' touch /data/x 2> /dev/null"
check "game wrote its log to the volume" "$DOCKER exec '$NAME' sh -c 'ls /data/godot/app_userdata/*/logs/godot.log' > /dev/null 2>&1"
for i in $(seq 1 15); do
	[ "$($DOCKER inspect "$NAME" --format '{{.State.Health.Status}}')" = "healthy" ] && break
	sleep 1
done
check "health check turns healthy" "[ \"\$($DOCKER inspect '$NAME' --format '{{.State.Health.Status}}')\" = 'healthy' ]"

# 4. A frozen main loop must be reported.
$DOCKER kill --signal=SIGSTOP "$NAME" > /dev/null
for i in $(seq 1 45); do
	[ "$($DOCKER inspect "$NAME" --format '{{.State.Health.Status}}')" = "unhealthy" ] && break
	sleep 1
done
check "health check turns unhealthy when the game freezes" "[ \"\$($DOCKER inspect '$NAME' --format '{{.State.Health.Status}}')\" = 'unhealthy' ]"
$DOCKER kill --signal=SIGCONT "$NAME" > /dev/null
sleep 1

# 5. Stop.
START=$(date +%s)
$DOCKER stop -t 45 "$NAME" > /dev/null
STOP_SECONDS=$(($(date +%s) - START))
CODE=$($DOCKER inspect "$NAME" --format '{{.State.ExitCode}}')
LOGS=$($DOCKER logs "$NAME" 2>&1)
check "stop gives exit code 0" "[ '$CODE' = '0' ]"
check "game got the stop request" "echo \"\$LOGS\" | grep -q 'TEST shutdown_requested reason=SIGTERM'"
check "stop is quick ($STOP_SECONDS s)" "[ $STOP_SECONDS -lt 10 ]"

echo "files in $OUT"
exit $FAIL
