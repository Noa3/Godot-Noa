#!/bin/bash
# Draw calls, CPU and GPU time and overdraw of impostor crowds: per cell and model against shared per cell,
# for 10 and 50 models, in Forward+, Mobile and Compatibility. Run it on a machine with a GPU:
#   GODOT=/path/to/godot misc/noa/packages/lod_kit/tests/run_gpu_bench.sh [instances]
# Writes every RESULT line to lod_kit_bench.txt in the current folder.
GODOT=${GODOT:-godot}
INSTANCES=${1:-100000}
HERE="$(cd "$(dirname "$0")/.." && pwd)"
: > lod_kit_bench.txt
for method in forward_plus mobile gl_compatibility; do
	for models in 10 50; do
		"$GODOT" --rendering-method "$method" --path "$HERE" -s tests/batch_test.gd -- --models=$models --instances=$INSTANCES 2>&1 | grep "^RESULT\|^FAIL\|SHADER ERROR" | tee -a lod_kit_bench.txt
	done
done
