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
run forward_plus_medium MEDIUM
run forward_plus_low LOW
run mobile_medium MEDIUM --rendering-method mobile
run compat_medium MEDIUM --rendering-method gl_compatibility --rendering-driver opengl3
run compat_high HIGH --rendering-method gl_compatibility --rendering-driver opengl3
run compat_low LOW --rendering-method gl_compatibility --rendering-driver opengl3
# Compatibility has no post processing, so its materials add the warm part of the veil themselves. At the SAME quality
# level the foliage of the crown picture must come out like Forward+ (it was 24 % darker and without the warm light once).
for level in medium high; do
python3 - "$OUT/forward_plus_$level/crown_stats.json" "$OUT/compat_$level/crown_stats.json" "$level" <<'PY' || fail=1
import json, sys
a, b = (json.load(open(f)) for f in sys.argv[1:3])
worst = 0.0
for k in ("luma", "r", "g", "b"):
    rel = abs(b[k] - a[k]) / max(a[k], 1e-6)
    worst = max(worst, rel)
    limit = 0.06 if k == "luma" else 0.08
    if rel > limit:
        print("FAIL crown %s at %s: Compatibility %.3f, Forward+ %.3f (%.1f %% off, limit %.0f %%)" % (k, sys.argv[3].upper(), b[k], a[k], rel * 100, limit * 100))
        sys.exit(1)
print("PASS crown foliage Compatibility vs Forward+ at %s (worst channel %.1f %% off)" % (sys.argv[3].upper(), worst * 100))
PY
done
if [ $fail = 0 ]; then echo "RESULT: PASS"; else echo "RESULT: FAIL"; fi
exit $fail
