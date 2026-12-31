#!/bin/bash
# Usage: run.sh <godot editor binary> [renderer: forward_plus|mobile]
# Needs Vulkan (a GPU, or Xvfb + lavapipe). Prints texture memory with and without free_tileset_source_texture and
# checks that both screenshots are byte-identical.
set -e
G=$(readlink -f "$1"); R=${2:-forward_plus}
cd "$(dirname "$0")"
"$G" --headless --path . -s make_atlas.gd >/dev/null 2>&1
"$G" --headless --path . --import >/dev/null 2>&1
for f in 0 1; do
	echo -n "free=$f: "
	"$G" --path . --rendering-method "$R" --rendering-driver vulkan --audio-driver Dummy --resolution 640x352 -- tile=16 padding=1 free=$f shot=/tmp/tile_shot_$f.png 2>&1 | grep '^{'
done
if cmp -s /tmp/tile_shot_0.png /tmp/tile_shot_1.png; then echo "screenshots identical"; else echo "SCREENSHOTS DIFFER"; exit 1; fi
rm -rf .godot atlas.png atlas.png.import main.gd.uid make_atlas.gd.uid
