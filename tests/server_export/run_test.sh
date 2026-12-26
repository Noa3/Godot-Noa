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
