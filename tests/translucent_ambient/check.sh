#!/bin/bash
# For the PC run: linear brightness and render time, setting off against on, in all three renderers.
# usage: check.sh <godot binary (a build with Vulkan and OpenGL)> [extra test args, e.g. --sun=1.0]
# Each line: renderer, scene, setting, MEAN_LEAF_LIN (linear colour of the leaf area), MEAN_LIN, RENDER_MS (gpu and cpu, ms per frame).
# Scenes: "sky" (ambient light of the sky only) and "sdfgi" (SDFGI with the GI buffers, the Forward+ case of a forest).
# Expect: with BACKLIGHT the leaf area gets brighter with the setting on, with --backlight=0 nothing changes.
bin=$1; shift
user_args=("$@")
dir="$(dirname "$0")"
for r in "forward_plus vulkan" "mobile vulkan" "gl_compatibility opengl3"; do
	read -r method driver <<< "$r"
	for scene in "sky" "sdfgi"; do
		if [ "$scene" = "sdfgi" ] && [ "$method" != "forward_plus" ]; then continue; fi
		extra=""; [ "$scene" = "sdfgi" ] && extra="--sdfgi=1 --sun=1.0"
		for mode in off on; do
			for bl in 1 0; do
				out=$(RM=$method DRIVER=$driver "$dir/run.sh" "$bin" $mode $extra --backlight=$bl "${user_args[@]}" 2>&1 | tr '\n' ' ')
				echo "$method $scene setting=$mode backlight=$bl: $out"
			done
		done
	done
done
