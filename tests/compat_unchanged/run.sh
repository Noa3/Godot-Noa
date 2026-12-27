#!/usr/bin/env bash
# Checks that existing Compatibility scenes render the same with two binaries (hdr_look is off in this project).
# Usage: tests/compat_unchanged/run.sh <reference binary, built from master> <binary under test>
# Needs xvfb-run or a display, and a working OpenGL driver (LIBGL_ALWAYS_SOFTWARE=1 is fine). Expect:
# every scene IDENTICAL except "spot" (shadow bias fix), which must differ.
set -u
REF=${1:?usage: run.sh <reference binary> <binary under test>}
NEW=${2:?usage: run.sh <reference binary> <binary under test>}
HERE=$(cd "$(dirname "$0")" && pwd)
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
cp -r "$HERE" "$TMP/p"; mkdir -p "$TMP/p/.godot"; printf 'list=Array[Dictionary]([])\n' > "$TMP/p/.godot/global_script_class_cache.cfg"
RUN=(); [ -z "${DISPLAY:-}" ] && RUN=(xvfb-run -a)
fail=0
for scene in sky directional omni glow fog unshaded_vertex spot; do
	for which in ref new; do
		bin=$REF; [ $which = new ] && bin=$NEW
		"${RUN[@]}" "$bin" --path "$TMP/p" --script res://scenes.gd --rendering-method gl_compatibility --rendering-driver opengl3 \
			--write-movie "$TMP/$scene-$which.png" --fixed-fps 30 --quit-after 5 -- $scene > "$TMP/$scene-$which.log" 2>&1
	done
	res=$(python3 - "$TMP/$scene-ref.png" "$TMP/$scene-new.png" <<'PY'
import sys, glob
from PIL import Image, ImageChops
def last(p):
    base = p[:-4]
    files = sorted(glob.glob(base + "*.png"))
    return Image.open(files[-1]).convert("RGB")
a, b = last(sys.argv[1]), last(sys.argv[2])
bbox = ImageChops.difference(a, b).getbbox()
print("IDENTICAL" if bbox is None else "DIFFERENT")
PY
)
	want=IDENTICAL; [ $scene = spot ] && want=DIFFERENT
	if [ "$res" = "$want" ]; then echo "$scene: $res (ok)"; else echo "$scene: $res (expected $want)"; fail=1; fi
done
[ $fail = 0 ] && echo "RESULT: PASS" || echo "RESULT: FAIL"
exit $fail
