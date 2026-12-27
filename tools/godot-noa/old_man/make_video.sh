#!/usr/bin/env bash
# One command for the 15 s clip (1920x1080, 60 fps): slow push-in and orbit, breathing, head and eye movement from FaceRig, sweat from SkinSweat.
# Usage: make_video.sh <godot editor binary> <assets dir> <out.mp4> [raster|pt] [spp]
# Needs: a GodotN build with SkinSweat (PR 638/646) for the sweat, StrandHairMaterial (PR 624) for the hair; without them the clip still renders (std hair, no sweat).
# Environment: LS (light scale, default 1.15), SWEAT (amount, default 0.7, 0 = off), HAIRFILL (default 0 = off: the copied side strands read as a grey sheet over the temple; try 0.3 to test), CRF (default 14).
set -eu
GODOT=${1:?godot binary}; ASSETS=${2:?assets dir}; OUT=${3:?out.mp4}; MODE=${4:-raster}; SPP=${5:-16}
SKINARGS=${SKINARGS:-}   # extra skin options for experiments, e.g. SKINARGS="--oil=0.6"
LS=${LS:-1.15}; SWEAT=${SWEAT:-0.7}; HAIRFILL=${HAIRFILL:-0}; CRF=${CRF:-14}
HERE=$(cd "$(dirname "$0")" && pwd)
TMP=$(mktemp -d)
EXTRA=""
[ "$SWEAT" != "0" ] && [ -f "$ASSETS/sweat_rate.png" ] && EXTRA="$EXTRA --sweat=$SWEAT --sweat_t=10 --sweat_size=2048 --sweat_run"
[ "$HAIRFILL" != "0" ] && EXTRA="$EXTRA --hair_fill=$HAIRFILL"
"$GODOT" --headless --path "$HERE/project" --import > "$TMP/import.log" 2>&1 || true
# the movie writer records every frame, including the ones the scene needs to load; the clip itself starts when the scene reports ready
"$GODOT" --path "$HERE/project" --rendering-method forward_plus --write-movie "$TMP/clip.avi" --fixed-fps 60 --quit-after 1500 -- \
  --assets="$ASSETS" --video --skin=noa --eye=noa --eyelids --hair=strand --light=portrait_soft --lightscale=$LS --tonemap=linear \
  --mode=$MODE --spp=$SPP --bounces=8 --size=1920x1080 $EXTRA $SKINARGS > "$TMP/run.log" 2>&1 || true
N=$(grep -h "WAIT_READY done" "$TMP/run.log" | tail -1 | sed 's/.*, \([0-9]*\) frames.*/\1/')
N=${N:-0}
echo "ready after $N frames; encoding 900 frames"
ffmpeg -y -loglevel error -i "$TMP/clip.avi" -vf "trim=start_frame=$N,setpts=PTS-STARTPTS" -frames:v 900 -r 60 -c:v libx264 -crf "$CRF" -pix_fmt yuv420p "$OUT"
for T in 0.5 3.5 6.0 10.0 14.5; do ffmpeg -y -loglevel error -ss $T -i "$OUT" -frames:v 1 "${OUT%.mp4}_still_${T}s.png"; done   # stills for the review (lit edge, sweat, hair)
cp "$TMP/run.log" "${OUT%.mp4}.log"
echo "done: $OUT (log ${OUT%.mp4}.log)"
