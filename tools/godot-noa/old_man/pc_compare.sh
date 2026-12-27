#!/usr/bin/env bash
# One command for the PC: the old man in the engine, raster (Forward+) and path tracing, front and three-quarter, same size and light
# as the Cycles reference (cycles_v36_front/three.png, 1050x1320). Standard materials ("std") and the fork's SkinMaterial/EyeMaterial ("noa").
# Usage: pc_compare.sh <godot editor binary> <assets dir with old_man.glb and tex/> <out dir> [spp, default 8]
set -u
GODOT=${1:?godot binary}
ASSETS=${2:?assets dir}
OUT=${3:?out dir}
SPP=${4:-8}
HERE=$(cd "$(dirname "$0")" && pwd)
P=$HERE/project
mkdir -p "$OUT"
"$GODOT" --headless --path "$P" --import > "$OUT/import.log" 2>&1
: > "$OUT/frametimes.txt"
for MAT in std noa; do
  for MODE in raster pt; do
    for VIEW in v36front v36three; do
      N=${MODE}_${MAT}_${VIEW}
      LIGHT=portrait; [ "$VIEW" = v36front ] && LIGHT=portrait_soft   # front: larger softer key, weak fill (Cycles: --softlight)
      "$GODOT" --path "$P" --rendering-method forward_plus -- --assets="$ASSETS" --light=$LIGHT --view=$VIEW --mode=$MODE \
        --skin=$MAT --eye=$MAT --spp=$SPP --bounces=8 --size=1050x1320 --out="$OUT/$N.png" > "$OUT/$N.log" 2>&1
      echo "$N $(grep -h 'OLDMAN FRAMETIME' "$OUT/$N.log" | tail -1)" | tee -a "$OUT/frametimes.txt"
      grep -h 'ERROR\|WARNING\|available=' "$OUT/$N.log" | grep -v 'leaked' | head -5
    done
  done
done
echo "done: $OUT (png + log per run, frametimes.txt)"
