#!/bin/bash
# Small object culling (rendering/limits/small_object_culling/min_pixels): objects drawn, frame time and picture difference.
# Usage: tools/godot-noa/small_object_cull_bench.sh <godot template or editor> "<minpx list>" [renderer] [-- extra bench args]
#   e.g.  small_object_cull_bench.sh bin/godot...template_release.x86_64 "0 1 2" forward_plus --far=4000
# Prints one RESULT line per setting and, against the first setting in the list (use 0 first), the number of pixels that
# differ by more than 16/255 in any channel. Needs a display (e.g. Xvfb :99) and software Vulkan (lavapipe) / GL.
set -u
EXE="$(realpath "$1")"
LIST="$2"
RENDERER="${3:-forward_plus}"
shift 3 2>/dev/null || shift $#
SRC="$(cd "$(dirname "$0")/../../tests/small_object_culling" && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
cp -r "$SRC" "$WORK/proj"
python3 "$(dirname "$0")/make_test_pck.py" "$WORK/proj" "$WORK/game.pck"
mkdir -p "$WORK/run"
cp "$EXE" "$WORK/run/game"
cp "$WORK/game.pck" "$WORK/run/game.pck"
export DISPLAY="${DISPLAY:-:99}"
export VK_ICD_FILENAMES="${VK_ICD_FILENAMES:-/usr/share/vulkan/icd.d/lvp_icd.json}"
export LIBGL_ALWAYS_SOFTWARE=1
drv=vulkan
[ "$RENDERER" = gl_compatibility ] && drv=opengl3
first=""
for m in $LIST; do
	png="$WORK/pic_$m.png"
	"$WORK/run/game" --rendering-method "$RENDERER" --rendering-driver "$drv" --resolution "${RES:-640x360}" --fixed-fps 60 -- --minpx="$m" --out="$png" "$@" 2>&1 | grep "^RESULT\|SCRIPT ERROR\|^ERROR: [^C]"
	if [ -z "$first" ]; then
		first="$png"
	elif [ -f "$first" ] && [ -f "$png" ]; then
		python3 - "$first" "$png" "$m" <<'PY'
import sys
from PIL import Image
import numpy as np
a = np.array(Image.open(sys.argv[1]).convert("RGB")).astype(int)
b = np.array(Image.open(sys.argv[2]).convert("RGB")).astype(int)
d = np.abs(a - b).max(axis=2)
print("DIFF minpx=%s pixels_differing=%d of %d (%.3f %%) max_channel_diff=%d" % (sys.argv[3], int((d > 16).sum()), d.size, 100.0 * (d > 16).sum() / d.size, int(d.max())))
PY
	fi
	[ -n "${KEEP_PICS:-}" ] && cp "$png" "$KEEP_PICS/pic_${RENDERER}_$m.png"
done
