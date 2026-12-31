#!/bin/bash
# Static shadow cache: does it pay on this GPU? Runs the shadow scene with the cache off and on for growing numbers of
# casters in range (cache=0 off, 1 always on, 2 default settings = with the cost gate) and prints one line per run (gpu_ms is the driver's GPU time; wall time median_ms is the fallback when
# the driver reports none). Usage: sweep.sh <godot binary> [renderer] [extra scene arguments]
# Example: sweep.sh ./godot.linuxbsd.template_release.x86_64 forward_plus --lighttype=spot
GODOT=${1:?usage: sweep.sh <godot binary> [renderer] [scene args]}
RENDERER=${2:-forward_plus}
shift 2
cd "$(dirname "$0")" || exit 1
for sphere in 0 24 64; do
	for n in 250 1000 4000 15000; do
		for cache in 0 1 2; do
			if [ "$cache" = 0 ]; then
				printf '[rendering]\nlights_and_shadows/positional_shadow/static_cache/enabled=false\n' > override.cfg
			elif [ "$cache" = 1 ]; then
				printf '[rendering]\nlights_and_shadows/positional_shadow/static_cache/min_static_cost=0\n' > override.cfg
			else
				rm -f override.cfg
			fi
			echo -n "sphere=$sphere n=$n cache=$cache  "
			"$GODOT" --path . --resolution 1280x720 --rendering-method "$RENDERER" -- --mode=shadow --n=$n --lights=3 --range=120 --movers=1 --cam=wide --sphere=$sphere --frames=150 "$@" 2>&1 | grep "RESULT shadow" | sed 's/.*median_ms/median_ms/'
		done
	done
done
rm -f override.cfg
