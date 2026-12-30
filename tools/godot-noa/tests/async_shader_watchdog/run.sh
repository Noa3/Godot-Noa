#!/usr/bin/env bash
# Safety net of the asynchronous shader compilation: a compile that never finishes (debug_stall_compile) must fall back
# after timeout_seconds of drawn time, with one warning, and a pause without drawing must not count.
# Usage: run.sh /absolute/path/to/godot  (an editor build, or a template build made with disable_path_overrides=no with the Forward+ renderer; uses xvfb-run and lavapipe, Vulkan software rendering)
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
GODOT="${1:?path to the godot binary}"
OUT="${OUT:-/tmp/async_shader_watchdog}"
rm -rf "$OUT"; mkdir -p "$OUT"
cp "$HERE"/main.gd "$HERE"/main.tscn "$HERE"/project.godot "$OUT"/
fail=0
for variant in plain pause; do
	extra=()
	[ "$variant" = pause ] && extra=(-- --pause)
	timeout 180 xvfb-run -a -s "-screen 0 1280x720x24" "$GODOT" --path "$OUT" --rendering-driver vulkan "${extra[@]}" > "$OUT/$variant.log" 2>&1
	code=$?
	warnings=$(grep -c "Asynchronous shader compilation:" "$OUT/$variant.log" || true)
	echo "== $variant: exit $code, warnings $warnings"
	grep -E "^(PASS|FAIL|DONE|pending|renderer)" "$OUT/$variant.log" | cut -c1-300
	if grep -q "Formatting error" "$OUT/$variant.log"; then echo "$variant: FAIL formatting error in a message"; fail=1; fi
	grep -q "^\[async shaders\] mesh" "$OUT/$variant.log" || { echo "$variant: FAIL log_pending printed no instance"; fail=1; }
	if [ $code -ne 0 ] || [ "$warnings" != 1 ] || grep -q "^FAIL" "$OUT/$variant.log" || ! grep -q "^DONE" "$OUT/$variant.log"; then
		echo "$variant: FAILED"; tail -25 "$OUT/$variant.log"; fail=1
	fi
done
[ $fail -eq 0 ] && echo "async_shader_watchdog: ALL OK"
exit $fail
