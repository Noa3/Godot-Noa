#!/usr/bin/env bash
# Checks application/run/main_script and --still. Usage: tests/main_script_still/run.sh <godotn binary> [extra arguments]
# Needs a display driver (xvfb-run is fine) and any working GPU driver.
set -u
BIN=${1:?usage: run.sh <godotn binary> [extra arguments]}
shift
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$(mktemp -d)
RUN=()
[ -z "${DISPLAY:-}" ] && RUN=(xvfb-run -a)
mkdir -p "$HERE/.godot"
printf 'list=Array[Dictionary]([])\n' > "$HERE/.godot/global_script_class_cache.cfg"
fail=0
"${RUN[@]}" "$BIN" --path "$HERE" --still "$OUT/ok.png" "$@" > "$OUT/ok.log" 2>&1 || { echo "FAIL: exit code $? for a good project"; fail=1; }
python3 - "$OUT/ok.png" <<'PY' || fail=1
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert("RGB")
r, g, b = im.getpixel((im.width // 2, im.height // 2))
if not (r > 200 and 90 < g < 200 and b < 120):
    print("FAIL: centre pixel", (r, g, b), "is not orange")
    sys.exit(1)
PY
ls "$OUT" | grep -q "_still_frame" && { echo "FAIL: temporary frames left behind"; fail=1; }
# A script that does not parse must not give exit code 0
cp "$HERE/main.gd" "$OUT/bad.gd"; echo 'func broken() -> void:
	undefined_function()
func _process(_d: float) -> bool:
	broken()
	return false' >> "$OUT/bad.gd"
mkdir -p "$OUT/bad/.godot" && cp "$HERE/project.godot" "$OUT/bad/" && cp "$OUT/bad.gd" "$OUT/bad/main.gd" && cp "$HERE/.godot/global_script_class_cache.cfg" "$OUT/bad/.godot/"
"${RUN[@]}" "$BIN" --path "$OUT/bad" --still "$OUT/bad.png" "$@" > "$OUT/bad.log" 2>&1
[ $? -ne 0 ] || { echo "FAIL: a script error gave exit code 0"; fail=1; }
[ $fail -eq 0 ] && echo "RESULT: PASS" || { echo "RESULT: FAIL (logs in $OUT)"; exit 1; }
