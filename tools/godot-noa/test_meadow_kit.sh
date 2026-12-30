#!/usr/bin/env bash
# Looks at the Meadow Kit from five places with the play test (test_framework package) in Forward+, Mobile and
# Compatibility and at every quality step. Fails on a script, shader or engine error, a black picture, a hang.
#
#   tools/godot-noa/test_meadow_kit.sh <godot binary> [output folder]
#
# Needs a display and a GPU driver, or xvfb-run and Mesa's software Vulkan/GL like test_stage_kit.sh. Pictures and
# contact sheets (look_sheet.png) go to <output folder>/<renderer>_<quality>/.
set -u
BIN=${1:?usage: test_meadow_kit.sh <godot binary> [output folder]}
OUT=${2:-/tmp/meadow_kit_shots}
HERE=$(cd "$(dirname "$0")/../.." && pwd)
PROJECT="$HERE/misc/noa/packages/meadow_kit"
CLI="$HERE/misc/noa/packages/test_framework/addons/test_framework/playtest_cli.gd"
mkdir -p "$OUT" "$PROJECT/.godot"
# A project that was never opened in the editor has no class list; the global class Meadow needs it.
cat > "$PROJECT/.godot/global_script_class_cache.cfg" <<'CACHE'
list=Array[Dictionary]([{
"base": &"Node3D",
"class": &"Meadow",
"icon": "",
"is_abstract": false,
"is_tool": true,
"language": &"GDScript",
"path": "res://addons/meadow_kit/meadow.gd"
}])
CACHE
RUN=()
if [ -z "${DISPLAY:-}" ]; then RUN=(xvfb-run -a -s "-screen 0 1280x720x24"); fi
TIMEOUT=${MEADOW_KIT_TIMEOUT:-240}
fail=0
run() { # name quality renderer-args...
	local name=$1 quality=$2; shift 2
	rm -rf "$OUT/$name"
	MEADOW_QUALITY=$quality "${RUN[@]}" timeout -k 10 "$TIMEOUT" "$BIN" --path "$PROJECT" "$@" -s "$CLI" -- \
		--play=res://tests/play_look.gd --out="$OUT/$name" --stall=120 --timeout=$((TIMEOUT - 20)) > "$OUT/$name.log" 2>&1
	local code=$?
	if [ $code = 0 ] && [ -f "$OUT/$name/look_sheet.png" ]; then echo "PASS $name"; else echo "FAIL $name (exit $code, see $OUT/$name.log)"; fail=1; fi
}
run forward_plus_high HIGH
run forward_plus_low LOW
run mobile_medium MEDIUM --rendering-method mobile
run compat_medium MEDIUM --rendering-method gl_compatibility --rendering-driver opengl3
run compat_low LOW --rendering-method gl_compatibility --rendering-driver opengl3
if [ $fail = 0 ]; then echo "RESULT: PASS"; else echo "RESULT: FAIL"; fi
exit $fail
