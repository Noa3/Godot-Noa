#!/bin/bash
# Frame time of the smoke at 32, 48 and 64 steps, with and without the new edge and floor effects.
# Usage: tests/smoke_clouds/measure_steps.sh <path-to-godot-binary> [extra godot arguments, e.g. --rendering-method mobile]
# Runs with --disable-vsync. The binary needs the smoke_clouds and godot_physics_3d modules. Run it on a real GPU; the numbers are milliseconds per frame.
# Each line is "<camera> steps=<n> look=<new|old> FRAME_MS <ms>". Take the same run twice and look at the second.
set -u
GODOT=${1:?usage: measure_steps.sh <godot binary> [godot args]}
shift
cd "$(dirname "$0")"
# Without --disable-vsync every run sits at the refresh rate of the screen and the numbers say nothing.
for camera in front inside; do
	for steps in 32 48 64; do
		for look in new old; do
			extra=()
			if [ "$look" = old ]; then
				extra=(--rough=0 --spread=0 --surf=0)
			fi
			ms=$("$GODOT" "$@" --disable-vsync --path . -- --scene=day --sun=1.2 --seconds=6 --camera=$camera --steps=$steps "${extra[@]}" --time=120 --out=/tmp/smoke_measure.png 2>&1 | grep -o 'FRAME_MS.*' | head -1)
			echo "$camera steps=$steps look=$look $ms"
		done
	done
done
