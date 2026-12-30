#!/bin/bash
# Camera near/far: depth precision and cost in the three renderers.
# Usage: tools/godot-noa/camera_far_bench.sh <godot template or editor> <case: zfight|cost> [renderers: forward_plus mobile gl_compatibility] [extra args after --]
# Needs a display (e.g. Xvfb :99) and software Vulkan (lavapipe) / software GL for the cloud.
set -u
EXE="$(realpath "$1")"
CASE="$2"
RENDERERS="${3:-forward_plus mobile gl_compatibility}"
shift 3 2>/dev/null || shift $#
SRC="$(cd "$(dirname "$0")/../../tests/camera_far" && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
cp -r "$SRC" "$WORK/proj"
# MOBILE_FLOAT_DEPTH=1: turn on rendering/forward_mobile/float_depth_buffer for the run.
if [ "${MOBILE_FLOAT_DEPTH:-0}" = 1 ]; then
	echo "forward_mobile/float_depth_buffer=true" >> "$WORK/proj/project.godot"
fi
python3 "$(dirname "$0")/make_test_pck.py" "$WORK/proj" "$WORK/game.pck"
mkdir -p "$WORK/run"
cp "$EXE" "$WORK/run/game"
cp "$WORK/game.pck" "$WORK/run/game.pck"
export DISPLAY="${DISPLAY:-:99}"
export VK_ICD_FILENAMES="${VK_ICD_FILENAMES:-/usr/share/vulkan/icd.d/lvp_icd.json}"
export LIBGL_ALWAYS_SOFTWARE=1
for r in $RENDERERS; do
	drv=vulkan
	[ "$r" = gl_compatibility ] && drv=opengl3
	echo "===== $r"
	"$WORK/run/game" --rendering-method "$r" --rendering-driver "$drv" --resolution "${RES:-64x64}" --fixed-fps 60 -- --case="$CASE" "$@" 2>&1 | grep "^RESULT\|SCRIPT ERROR\|^ERROR: [^C]"
done
