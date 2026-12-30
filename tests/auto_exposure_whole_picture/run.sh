#!/bin/bash
# Usage: run.sh <godot binary> [extra engine arguments, e.g. --resolution 1920x1080]
# Runs the test twice, with "rendering/camera/auto_exposure/measure_whole_picture" off and on (through override.cfg), and
# prints the ratio of the brightness of the dark part, which should be about 0.093 (= 0.02 / 0.216).
set -e
GODOT="$1"
shift
cd "$(dirname "$0")"
trap 'rm -f override.cfg' EXIT
values=()
for mode in false true; do
	printf '[rendering]\n\ncamera/auto_exposure/measure_whole_picture=%s\n' "$mode" > override.cfg
	out=$("$GODOT" --path . --rendering-driver vulkan "$@" 2>&1 | grep AUTOEXP || true)
	echo "measure_whole_picture=$mode: $out"
	values+=("$(echo "$out" | sed -n 's/.*dark=\([0-9.]*\).*/\1/p')")
done
python3 - "${values[0]}" "${values[1]}" <<'PY'
import sys
off, on = float(sys.argv[1]), float(sys.argv[2])
ratio = on / off if off > 0 else 0.0
print("ratio on/off = %.4f (expected about 0.093)" % ratio)
sys.exit(0 if 0.05 < ratio < 0.15 else 1)
PY
