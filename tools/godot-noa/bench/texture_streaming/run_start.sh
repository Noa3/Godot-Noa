#!/bin/sh
# Usage: run_start.sh <godot binary> [extra godot arguments, for example --rendering-driver vulkan]
# Run in the bench project folder (made by make_project.py, textures imported). Three modes, three runs each:
# first run is read from a cold disk cache, take the best of the rest.
GODOT="$1"
shift
for mode in off streaming small; do
	case $mode in
	off) printf '[rendering]\ntextures/streaming/enabled=false\n' >override.cfg ;;
	streaming) printf '[rendering]\ntextures/streaming/enabled=true\n' >override.cfg ;;
	small) printf '[rendering]\ntextures/streaming/enabled=true\ntextures/streaming/start_small/enabled=true\ntextures/streaming/start_small/max_size=128\n' >override.cfg ;;
	esac
	for run in 1 2 3; do
		echo "$mode run $run: $("$GODOT" --path . --resolution 1920x1080 "$@" -s bench_start.gd 2>&1 | grep '^START')"
	done
done
rm -f override.cfg
