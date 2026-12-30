#!/bin/bash
# C# variant of run_test.sh: exports tests/server_docker/csharp/ as a dedicated server with the Docker option, builds the
# image through the export (runtime-deps base with the .NET runtime), starts it and checks start, logs and stop.
# usage: run_csharp_test.sh MONO_EDITOR MONO_SERVER_TEMPLATE [NUPKG_DIR]
#   NUPKG_DIR = folder with Godot.NET.Sdk and GodotSharp .nupkg files (default: <editor folder>/GodotSharp/Tools/nupkgs)
EDITOR_BIN=${1:?path to the Mono editor binary}
TEMPLATE=${2:?path to the Mono server export template (release, linux)}
NUPKGS=${3:-$(dirname "$EDITOR_BIN")/GodotSharp/Tools/nupkgs}
DOCKER=${DOCKER:-docker}
DIR=$(cd "$(dirname "$0")/csharp" && pwd)
OUT=$(mktemp -d)
FAIL=0
IMAGE="gn-docker-cs-test:$$"
NAME="gn-docker-cs-test-$$"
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
cp "$DIR"/project.godot "$DIR"/main.tscn "$DIR"/Main.cs "$DIR"/ServerCs.csproj "$PROJECT"/
printf '<?xml version="1.0" encoding="utf-8"?>\n<configuration>\n  <packageSources>\n    <add key="godot-local" value="%s" />\n  </packageSources>\n</configuration>\n' "$NUPKGS" > "$PROJECT/NuGet.Config"
(cd "$PROJECT" && dotnet new sln --format sln -n ServerCs > /dev/null 2>&1 && dotnet sln add ServerCs.csproj > /dev/null 2>&1)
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
PRESET

"$EDITOR_BIN" --headless --path "$PROJECT" --build-solutions --quit > "$OUT/build.log" 2>&1
"$EDITOR_BIN" --headless --path "$PROJECT" --import > "$OUT/import.log" 2>&1
mkdir -p "$OUT/export"
"$EDITOR_BIN" --headless --path "$PROJECT" --export-release server "$OUT/export/game.x86_64" > "$OUT/export.log" 2>&1

check "export wrote the program and the pack" "[ -f '$OUT/export/game.x86_64' ] && [ -f '$OUT/export/game.pck' ]"
check "export has the .NET data folder" "ls -d '$OUT/export'/data_* > /dev/null 2>&1"
check "Dockerfile uses the .NET base" "grep -q 'FROM mcr.microsoft.com/dotnet/runtime-deps' '$OUT/export/Dockerfile'"
check "export log says the image was built" "grep -q 'Image $IMAGE was built with' '$OUT/export.log'"
SIZE=$($DOCKER image inspect "$IMAGE" --format '{{.Size}}' 2> /dev/null || echo 0)
echo "info image size: $((SIZE / 1024 / 1024)) MB (export folder $(du -sm "$OUT/export" | cut -f1) MB)"

START=$(date +%s%N)
$DOCKER run -d --name "$NAME" --read-only --tmpfs /tmp -v "$NAME-data:/data" -e SERVER_MAX_PLAYERS=9 \
	--health-interval=3s --health-timeout=3s --health-retries=2 --health-start-period=2s "$IMAGE" > /dev/null
for i in $(seq 1 100); do
	$DOCKER logs "$NAME" 2>&1 | grep -q "TEST csharp running" && break
	sleep 0.1
done
echo "info start to first C# log line: $((($(date +%s%N) - START) / 1000000)) ms"
sleep 4
LOGS=$($DOCKER logs "$NAME" 2>&1)
check "C# code runs in the container" "echo \"\$LOGS\" | grep -q 'TEST csharp running=true dedicated=true'"
check "ServerRuntime is reachable from C#" "echo \"\$LOGS\" | grep -q 'TEST serverruntime=true'"
check "environment setting reaches C# code" "echo \"\$LOGS\" | grep -q 'TEST max_players=9'"
echo "info $(echo "$LOGS" | grep -E 'TEST (dotnet|culture)' | tr '\n' ' ')"
for i in $(seq 1 15); do
	[ "$($DOCKER inspect "$NAME" --format '{{.State.Health.Status}}')" = "healthy" ] && break
	sleep 1
done
check "health check turns healthy" "[ \"\$($DOCKER inspect '$NAME' --format '{{.State.Health.Status}}')\" = 'healthy' ]"
echo "info idle memory: $($DOCKER stats --no-stream --format '{{.MemUsage}} cpu {{.CPUPerc}}' "$NAME")"
check "process runs as 10001" "[ \"\$($DOCKER exec '$NAME' id -u 2> /dev/null)\" = '10001' ]"

T0=$(date +%s)
$DOCKER stop -t 45 "$NAME" > /dev/null
echo "info stop took $(($(date +%s) - T0)) s"
CODE=$($DOCKER inspect "$NAME" --format '{{.State.ExitCode}}')
LOGS=$($DOCKER logs "$NAME" 2>&1)
check "stop gives exit code 0" "[ '$CODE' = '0' ]"
check "C# code saw the close request" "echo \"\$LOGS\" | grep -q 'TEST close_request'"

echo "files in $OUT"
exit $FAIL
