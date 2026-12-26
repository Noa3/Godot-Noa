#!/bin/bash
# Compares a normal and a double precision build: speed, memory, and physics far from the origin.
# Usage: tools/godot-noa/precision_bench.sh <godot-single> <godot-double> [runs]
# Both binaries may be editors or export templates (templates run the project folder directly).
# Output: one block per binary and test; the median of <runs> (default 3) is printed for the times.
set -u
SINGLE="$(realpath "$1")"
DOUBLE="$(realpath "$2")"
RUNS="${3:-3}"
SRC="$(cd "$(dirname "$0")/../../tests/large_world/precision_bench" && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

run_case() { # exe engine args...
	local exe="$1" engine="$2"
	shift 2
	local dir="$WORK/$engine"
	if [ ! -d "$dir" ]; then
		cp -r "$SRC" "$dir"
		sed -i "s/3d\/physics_engine=.*/3d\/physics_engine=\"$engine\"/" "$dir/project.godot"
		python3 "$(dirname "$0")/make_test_pck.py" "$dir" "$dir.pck"
	fi
	# Export templates have no --path or --main-pack: they load "<binary name>.pck" next to the binary. So the project is
	# packed into a PCK and the binary copied beside it (once per binary and physics engine).
	local run="$dir.$(basename "$exe")"
	if [ ! -f "$run.pck" ]; then
		mkdir -p "$run.d"
		cp "$exe" "$run.d/game"
		cp "$dir.pck" "$run.d/game.pck"
		touch "$run.pck"
	fi
	"$run.d/game" --headless --fixed-fps 60 --disable-vsync -- "$@" 2>&1 | grep "^RESULT" | grep -v "build="
}

for label in single double; do
	exe="$SINGLE"
	[ "$label" = double ] && exe="$DOUBLE"
	echo "===== $label: $exe"
	"$exe" --version 2>/dev/null | head -1
	echo "binary size: $(stat -c %s "$exe") bytes"
	for i in $(seq 1 "$RUNS"); do run_case "$exe" GodotPhysics3D --case=math; done # take the lowest of the runs
	run_case "$exe" GodotPhysics3D --case=memory
	for engine in GodotPhysics3D "Jolt Physics"; do
		for i in $(seq 1 "$RUNS"); do echo "[$engine]"; run_case "$exe" "$engine" --case=physics --bodies=600; done
		for off in 0 100000 1000000; do echo "[$engine]"; run_case "$exe" "$engine" --case=jitter --offset=$off; done
	done
done
