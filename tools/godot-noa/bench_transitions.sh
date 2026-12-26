#!/bin/bash
# Runs bench_transition.gd for every pair of quality levels and for every part of the High -> Ultra switch.
# Usage: bench_transitions.sh <godot binary> <project path>
# Needs a window (no --headless) and an otherwise idle GPU. Each run is a fresh process, so one slow
# transition cannot influence the next.
GODOT="$1"
PROJECT="$2"
SCRIPT="$(cd "$(dirname "$0")" && pwd)/bench_transition.gd"
for from in 1 2 3 4; do
	for to in 1 2 3 4; do
		[ "$from" = "$to" ] && continue
		"$GODOT" --path "$PROJECT" --script "$SCRIPT" -- "$from" "$to" 2>&1 | grep TRANSITION
	done
done
for part in viewport shadows sdfgi_rays sdfgi_history fog ssil; do
	"$GODOT" --path "$PROJECT" --script "$SCRIPT" -- 3 4 "$part" 2>&1 | grep TRANSITION
done
