#!/usr/bin/env bash
# One command for the PC (v16): the old man in the engine, noa materials only, same size and light as the Cycles reference
# (cycles_v38_front/three.png, 1050x1320). Cycles uses the "Standard" view transform, so the engine runs with --tonemap=linear
# (v15 used Filmic, which made face and hair about 1.5x too bright against the Cycles picture).
# Usage: pc_compare.sh <godot editor binary> <assets dir with old_man.glb and tex/> <out dir> [spp for path tracing, default 32]
set -u
GODOT=${1:?godot binary}
ASSETS=${2:?assets dir}
OUT=${3:?out dir}
SPP=${4:-32}
HERE=$(cd "$(dirname "$0")" && pwd)
P=$HERE/project
mkdir -p "$OUT"
"$GODOT" --headless --path "$P" --import > "$OUT/import.log" 2>&1
: > "$OUT/frametimes.txt"
BASE="--skin=noa --eye=noa --tonemap=linear --bounces=8 --size=1050x1320"
run() {  # run <name> <view> <mode> <extra args...>
  local N=$1 VIEW=$2 MODE=$3; shift 3
  local LIGHT=portrait; [ "$VIEW" = v36front ] && LIGHT=portrait_soft
  "$GODOT" --path "$P" --rendering-method forward_plus -- --assets="$ASSETS" --light=$LIGHT --view=$VIEW --mode=$MODE --spp=$SPP $BASE "$@" --out="$OUT/$N.png" > "$OUT/$N.log" 2>&1
  echo "$N $(grep -h 'OLDMAN FRAMETIME' "$OUT/$N.log" | tail -1)" | tee -a "$OUT/frametimes.txt"
  grep -h 'ERROR\|WARNING\|available=' "$OUT/$N.log" | grep -v 'leaked' | head -5
}
for V in v36front v36three; do
  run raster_$V      $V raster --lightscale=0.7
  run raster_strand_$V $V raster --lightscale=0.7 --hair=strand      # StrandHairMaterial (PR 624) if the build has it
  run pt_$V          $V pt     --lightscale=0.7
done
run eyelids_v36front v36front raster --lightscale=0.7 --eyelids      # needs PR 634 (EyeMaterial lids); without it identical to raster_v36front
# v17: all new material features together (strand hair with occlusion in COLOR.a, eye lids); assets_v17 glb has COLOR.a, denser beard, loose strands
for V in v36front v36three; do
  run v17_raster_$V $V raster --lightscale=0.7 --hair=strand --eyelids
done
# sweat (PR 638): only if the assets dir has the sweat UV2 glb and masks (assets_v17_sweat)
if [ -f "$ASSETS/sweat_rate.png" ]; then
  run sweat_v36front v36front raster --lightscale=0.7 --hair=strand --eyelids --sweat=0.7 --sweat_t=10
fi
# diagnosis for the shirt (PC darker than Cycles, cloud brighter): shadows off, and a 3x brighter albedo
run diag_noshadow_v36front  v36front raster --lightscale=0.7 --noshadow
run diag_shirt3_v36front    v36front raster --lightscale=0.7 --shirtscale=3
run diag_filmic_v36front    v36front raster --lightscale=0.7 --tonemap=filmic
echo "done: $OUT (png + log per run, frametimes.txt)"
