#!/bin/bash
# Exports tests/server_export/project as a normal pack and as a dedicated server pack and checks the server export:
# size, report, what scripts read as data, and (with templates) that physics, ray casts and navigation give the same.
# usage: run_test.sh GODOT_EDITOR [NORMAL_TEMPLATE SERVER_TEMPLATE]
EDITOR=${1:?path to the godot editor binary}
NORMAL=${2:-}
SERVER=${3:-}
DIR=$(cd "$(dirname "$0")" && pwd)
WORK=$(mktemp -d)
cp -r "$DIR/project" "$WORK/project"
FAIL=0
check() { if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; FAIL=1; fi; }
size() { stat -c %s "$1"; }

cd "$WORK/project"
"$EDITOR" --headless --path . --script "$DIR/make_sample.gd" >/dev/null 2>&1
"$EDITOR" --headless --path . --import >/dev/null 2>&1
"$EDITOR" --headless --path . --export-pack normal "$WORK/normal.pck" >/dev/null 2>&1
"$EDITOR" --headless --path . --export-pack server "$WORK/server.pck" > "$WORK/export.log" 2>&1

check "both packs exist" "[ -f $WORK/normal.pck ] && [ -f $WORK/server.pck ]"
N=$(size "$WORK/normal.pck"); S=$(size "$WORK/server.pck")
echo "     normal pack $N bytes, server pack $S bytes"
check "server pack is smaller than half of the normal pack" "[ $S -lt $((N / 2)) ]"
check "report file written" "[ -f $WORK/server.pck.server-report.txt ]"
check "report names the textures" "grep -q 'Textures: 3 files' $WORK/server.pck.server-report.txt"
check "report names the sound" "grep -q 'Sounds: 1 files' $WORK/server.pck.server-report.txt"
check "report names the mesh" "grep -q 'Meshes: 1 files' $WORK/server.pck.server-report.txt"
check "height map kept because main.gd reads it" "grep -q 'heightmap.png (read as data by res://main.gd)' $WORK/server.pck.server-report.txt"
check "project files not changed" "cmp -s $WORK/project/main.tscn $DIR/project/main.tscn && cmp -s $WORK/project/main.gd $DIR/project/main.gd"

check "example files: server.cfg" "[ -f $WORK/server.cfg ]"
check "example files: start script" "[ -x $WORK/start-server.sh ] || grep -q 'exec ./server.x86_64' $WORK/start-server.sh"
check "example files: systemd unit with SIGTERM" "grep -q 'KillSignal=SIGTERM' $WORK/server.service"
check "example files: Dockerfile" "grep -q 'STOPSIGNAL SIGTERM' $WORK/Dockerfile"
check "no example files for the normal preset" "[ ! -e $WORK/normal.service ]"

# server_only folder: left out of the game for players, kept in the server export, errors for references.
mkdir -p "$WORK/project/game/server_only"
cat > "$WORK/project/game/server_only/secret.gd" <<'GD'
class_name SecretLogic
extends Node
func answer() -> int:
	return 42
GD
"$EDITOR" --headless --path "$WORK/project" --import >/dev/null 2>&1
"$EDITOR" --headless --path "$WORK/project" --export-pack normal "$WORK/so_normal.pck" > "$WORK/so_normal.log" 2>&1
"$EDITOR" --headless --path "$WORK/project" --export-pack server "$WORK/so_server.pck" > "$WORK/so_server.log" 2>&1
check "server_only left out of the normal pack" "! python3 $DIR/list_pack.py $WORK/so_normal.pck | grep -q 'server_only/'"
check "server_only in the server pack" "python3 $DIR/list_pack.py $WORK/so_server.pck | grep -q 'server_only/secret'"
check "no error without references" "! grep -q 'Server-only folder' $WORK/so_normal.log"
cat > "$WORK/project/client_bad.gd" <<'GD'
extends Node
const S = preload("res://game/server_only/secret.gd")
func _ready():
	print(SecretLogic.new().answer())
GD
"$EDITOR" --headless --path "$WORK/project" --export-pack normal "$WORK/so_bad.pck" > "$WORK/so_bad.log" 2>&1
check "error for a path into server_only" "grep -q 'client_bad.gd refers to a file in the server-only folder res://game/server_only' $WORK/so_bad.log"
check "error for a class from server_only" "grep -q 'client_bad.gd uses the class SecretLogic' $WORK/so_bad.log"
"$EDITOR" --headless --path "$WORK/project" --export-pack server "$WORK/so_bad_server.pck" > "$WORK/so_bad_server.log" 2>&1
check "no error in the server export" "! grep -q 'Server-only folder' $WORK/so_bad_server.log"
rm -f "$WORK/project/client_bad.gd"

if [ -n "$NORMAL" ] && [ -n "$SERVER" ]; then
	# A template runs the pack with the same name next to it.
	mkdir -p "$WORK/run_normal" "$WORK/run_server"
	cp "$NORMAL" "$WORK/run_normal/game"; cp "$WORK/normal.pck" "$WORK/run_normal/game.pck"
	cp "$SERVER" "$WORK/run_server/game"; cp "$WORK/server.pck" "$WORK/run_server/game.pck"
	(cd "$WORK/run_normal" && timeout 120 ./game --headless 2>&1 | grep '^TEST' > "$WORK/normal.out")
	(cd "$WORK/run_server" && timeout 120 ./game 2>&1 | grep '^TEST' > "$WORK/server.out")
	echo "--- normal template, normal pack"; cat "$WORK/normal.out"
	echo "--- server template, server pack"; cat "$WORK/server.out"
	check "game ran on both" "[ -s $WORK/normal.out ] && [ -s $WORK/server.out ]"
	check "same results (physics, ray cast, navigation, height map, mesh size, sound length)" "diff $WORK/normal.out $WORK/server.out"
	echo "     template sizes: normal $(size "$NORMAL") bytes, server $(size "$SERVER") bytes"
fi
echo "files in $WORK"
exit $FAIL
