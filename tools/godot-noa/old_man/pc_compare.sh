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
LS=${LS:-1.15}   # light scale: PC v18 showed face 0.26/0.30 against 0.458 (Cycles) at 0.7
HERE=$(cd "$(dirname "$0")" && pwd)
P=$HERE/project
mkdir -p "$OUT"
"$GODOT" --headless --path "$P" --import > "$OUT/import.log" 2>&1
: > "$OUT/frametimes.txt"
: > "$OUT/boxes.txt"   # linear luma of the boxes FACE x380-700 y480-760, SHIRT x100-400 y1180-1300, HAIR TOP x330-700 y330-470, beard box x430-640 y980-1060 (Cycles v38: face 0.458 shirt 0.253 hair top 0.563 beard 0.374 +-0.157)
SKINOPTS="--oil --veins --caps --micro --detail"   # the clip used these (each = 1.0); they are also the defaults now
BASE="--skin=noa --eye=noa --tonemap=linear --bounces=8 --size=1050x1320"
run() {  # run <name> <view> <mode> <extra args...>
  local N=$1 VIEW=$2 MODE=$3; shift 3
  local LIGHT=portrait; [ "$VIEW" = v36front ] && LIGHT=portrait_soft
  "$GODOT" --path "$P" --rendering-method forward_plus -- --assets="$ASSETS" --light=$LIGHT --view=$VIEW --mode=$MODE --spp=$SPP $BASE "$@" --out="$OUT/$N.png" > "$OUT/$N.log" 2>&1
  echo "$N $(grep -h 'OLDMAN FRAMETIME' "$OUT/$N.log" | tail -1)" | tee -a "$OUT/frametimes.txt"
  echo "$N $(grep -h 'OLDMAN BOX' "$OUT/$N.log" | tail -1 | sed 's/OLDMAN BOX //')" >> "$OUT/boxes.txt"
  grep -h 'ERROR\|WARNING\|available=' "$OUT/$N.log" | grep -v 'leaked' | head -5
}
for V in v36front v36three; do
  run raster_$V      $V raster --lightscale=$LS
  run raster_strand_$V $V raster --lightscale=$LS --hair=strand      # StrandHairMaterial (PR 624) if the build has it
  run pt_$V          $V pt     --lightscale=$LS --hair=strand $SKINOPTS      # same skin options and strand hair as the clip
  run pt_nodenoise_$V $V pt    --lightscale=$LS --hair=strand $SKINOPTS --denoiser=0
done
run eyelids_v36front v36front raster --lightscale=$LS --eyelids      # needs PR 634 (EyeMaterial lids); without it identical to raster_v36front
# v17: all new material features together (strand hair with occlusion in COLOR.a, eye lids); assets_v17 glb has COLOR.a, denser beard, loose strands
for V in v36front v36three; do
  run v17_raster_$V $V raster --lightscale=$LS --hair=strand --eyelids
done
# sweat (PR 638): only if the assets dir has the sweat UV2 glb and masks (assets_v17_sweat)
if [ -f "$ASSETS/sweat_rate.png" ]; then
  run sweat_v36front v36front raster --lightscale=$LS --hair=strand --eyelids --sweat=0.7 --sweat_t=10
fi
# diagnosis for the shirt: shadows off, normal map off, normal map off
run diag_noshadow_v36front  v36front raster --lightscale=$LS --noshadow
run diag_shirtnonormal_v36front v36front raster --lightscale=$LS --shirtnormal=0
run diag_filmic_v36front    v36front raster --lightscale=$LS --tonemap=filmic
echo "--- box luma (name: face shirt hairtop beard_mean beard_std)"; cat "$OUT/boxes.txt"
echo "done: $OUT (png + log per run, frametimes.txt)"
