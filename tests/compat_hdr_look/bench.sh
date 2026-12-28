#!/usr/bin/env bash
# Frame time with hdr_look off and on, at 1920x1080 with vsync off.
# Usage: tests/compat_hdr_look/bench.sh <godotn binary> [runs, default 8]
# Run it on a machine with a real GPU and no other GPU load. The runs alternate (off, on, off, on, ...), so clock speed
# and temperature drift hits both modes alike; running all of one mode first gave results that were off by a factor of 3.
# Prints the median of the runs for both modes and the difference.
# Environment: BENCH_FRAMES (default 300 measured frames; use fewer with a software rasteriser).
set -u
BIN=${1:?usage: bench.sh <godotn binary> [runs]}
RUNS=${2:-8}
DIR=$(cd "$(dirname "$0")" && pwd)
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
RUN=(); [ -z "${DISPLAY:-}" ] && RUN=(xvfb-run -a)
for mode in off on; do
	mkdir -p "$TMP/$mode/.godot"
	cp "$DIR/project.godot" "$TMP/$mode/"; cp "$DIR/bench.gd" "$TMP/$mode/main.gd"
	printf 'list=Array[Dictionary]([])\n' > "$TMP/$mode/.godot/global_script_class_cache.cfg"
	sed -i 's|^run/main_script=.*|run/main_script="res://main.gd"|' "$TMP/$mode/project.godot"
	[ $mode = on ] && printf 'gl_compatibility/hdr_look=true\n' >> "$TMP/$mode/project.godot"
done
run_one() {
	"${RUN[@]}" "$BIN" --path "$TMP/$1" --rendering-method gl_compatibility --rendering-driver opengl3 \
		--resolution 1920x1080 --disable-vsync 2>&1 | sed -n 's/^MEAN_FRAME_MS //p'
}
median() { printf '%s\n' "$@" | sort -n | sed -n "$(( ($# + 1) / 2 ))p"; }
off=(); on=()
for i in $(seq "$RUNS"); do
	off+=("$(run_one off)")
	on+=("$(run_one on)")
done
med_off=$(median "${off[@]}"); med_on=$(median "${on[@]}")
echo "hdr_look off: median ${med_off} ms per frame (runs: ${off[*]})"
echo "hdr_look on:  median ${med_on} ms per frame (runs: ${on[*]})"
awk -v a="$med_off" -v b="$med_on" 'BEGIN { printf "difference: %+.3f ms (%+.1f %%)\n", b - a, (b - a) / a * 100 }'
