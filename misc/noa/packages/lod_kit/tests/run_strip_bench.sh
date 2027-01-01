#!/bin/bash
# Tight impostor strips against the full quad: rasterized pixels, GPU and CPU time, picture difference, in
# Forward+, Mobile and Compatibility. Run it on a machine with a GPU:
#   GODOT=/path/to/godot misc/noa/packages/lod_kit/tests/run_strip_bench.sh [trees] [WxH]
# Also runs the picture-equality test (strip_test.gd). Writes every RESULT line to lod_kit_strip_bench.txt in
# the current folder.
GODOT=${GODOT:-godot}
TREES=${1:-20000}
SIZE=${2:-1920x1080}
HERE="$(cd "$(dirname "$0")/.." && pwd)"
: > lod_kit_strip_bench.txt
# one import first, otherwise the test scripts do not parse (the preloaded model script is not registered yet)
"$GODOT" --headless --path "$HERE" --import > /dev/null 2>&1
for method in forward_plus mobile gl_compatibility; do
	"$GODOT" --rendering-method "$method" --path "$HERE" -s tests/strip_test.gd 2>&1 | grep "^RESULT\|^FAIL\|^rasterized\|^worst\|^big\|SHADER ERROR" | sed "s/^/$method: /" | tee -a lod_kit_strip_bench.txt
	"$GODOT" --rendering-method "$method" --path "$HERE" -s tests/strip_bench.gd -- --trees=$TREES --size=$SIZE 2>&1 | grep "^RESULT\|^FAIL\|SHADER ERROR" | tee -a lod_kit_strip_bench.txt
done
