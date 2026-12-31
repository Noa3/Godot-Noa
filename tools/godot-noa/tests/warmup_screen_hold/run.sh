#!/usr/bin/env bash
# ShaderWarmupScreen stays on top of the new scene until its objects show real materials (async shader compilation).
# Variants: plain (ends when nothing is pending), stall (debug_stall_compile: ends by hold_timeout), pause (no frames drawn),
# fast (like stall, but a tiny window and no frame cap: more than 300 frames pass before the time limit, which must still decide).
# Usage: run.sh /absolute/path/to/godot  (module shader_warmup, Forward+; xvfb-run and lavapipe)
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
GODOT="${1:?path to the godot binary}"
OUT="${OUT:-/tmp/warmup_screen_hold}"
rm -rf "$OUT"; mkdir -p "$OUT"
fail=0
for variant in plain stall pause fast; do
	dir="$OUT/$variant"; mkdir -p "$dir"
	cp "$HERE"/*.gd "$HERE"/*.tscn "$HERE"/project.godot "$dir"/
	extra=()
	engine=()
	# plain: a long time limit, so the hold ends by readiness; stall and pause: the 3 s of the scene.
	[ "$variant" = plain ] && sed -i 's/hold_timeout = 3.0/hold_timeout = 60.0/' "$dir/warmup.tscn"
	[ "$variant" = stall ] && { echo 'shader_compiler/async_compile/debug_stall_compile=true' >> "$dir/project.godot"; extra=(-- --stall); }
	[ "$variant" = pause ] && extra=(-- --pause)
	[ "$variant" = fast ] && { echo 'shader_compiler/async_compile/debug_stall_compile=true' >> "$dir/project.godot"; engine=(--resolution 64x36 --disable-vsync); extra=(-- --stall --fast); }
	timeout 180 xvfb-run -a -s "-screen 0 1280x720x24" "$GODOT" --path "$dir" --rendering-driver vulkan "${engine[@]}" "${extra[@]}" > "$dir/run.log" 2>&1
	code=$?
	echo "== $variant: exit $code"
	grep -E "^(PASS|FAIL|DONE|level ready|hold gone)" "$dir/run.log" | cut -c1-250
	if [ $code -ne 0 ] || grep -q "^FAIL" "$dir/run.log" || ! grep -q "^DONE" "$dir/run.log"; then
		echo "$variant: FAILED"; tail -25 "$dir/run.log"; fail=1
	fi
done
[ $fail -eq 0 ] && echo "warmup_screen_hold: ALL OK"
exit $fail
