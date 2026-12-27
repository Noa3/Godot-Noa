#!/usr/bin/env bash
# Frame time with hdr_look off and on, at 1920x1080 with vsync off.
# Usage: tests/compat_hdr_look/bench.sh <godotn binary> [runs, default 3]
# Run it on a machine with a real GPU and no other GPU load. Prints the median of the runs for both modes.
# Environment: BENCH_FRAMES (default 300 measured frames; use fewer with a software rasteriser).
set -u
BIN=${1:?usage: bench.sh <godotn binary> [runs]}
RUNS=${2:-3}
DIR=$(cd "$(dirname "$0")" && pwd)
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
RUN=(); [ -z "${DISPLAY:-}" ] && RUN=(xvfb-run -a)
for mode in off on; do
	rm -rf "$TMP/p"; mkdir -p "$TMP/p/.godot"
	cp "$DIR/project.godot" "$TMP/p/"; cp "$DIR/bench.gd" "$TMP/p/main.gd"
	printf 'list=Array[Dictionary]([])\n' > "$TMP/p/.godot/global_script_class_cache.cfg"
	sed -i 's|^run/main_script=.*|run/main_script="res://main.gd"|' "$TMP/p/project.godot"
	[ $mode = on ] && printf 'gl_compatibility/hdr_look=true\n' >> "$TMP/p/project.godot"
	vals=()
	for i in $(seq "$RUNS"); do
		v=$("${RUN[@]}" "$BIN" --path "$TMP/p" --rendering-method gl_compatibility --rendering-driver opengl3 \
			--resolution 1920x1080 --disable-vsync 2>&1 | sed -n 's/^MEAN_FRAME_MS //p')
		vals+=("$v")
	done
	med=$(printf '%s\n' "${vals[@]}" | sort -n | sed -n "$(( (RUNS + 1) / 2 ))p")
	echo "hdr_look $mode: median ${med} ms per frame (runs: ${vals[*]})"
done
