#!/usr/bin/env bash
# Foto-Raum: render the same scene in default, preset and (on ray tracing cards) path tracing, and compare with Cycles.
#
#   run_photo_room.sh <godot editor binary> <work folder> [options]
#
# Options (environment variables):
#   MODES="default preset pt"  which runs to do (default: default preset)
#   GPU_INDEX=<n>              --gpu-index for Godot (to pick the RTX 5090 or the AMD iGPU; list with --verbose)
#   FORCE_LEVEL=<1..4>         force the quality level (use 3 on the iGPU to measure the photo look's cost; without it
#                              the automatic level picks Low there and the photo look draws nothing)
#   FRAMES=<n>                 at least this number of frames before the picture (default 150, 600 for pt). The run also waits until the
#                              renderer is ready (shaders compiled), so a picture never shows a placeholder look
#   PYTHON_BPY=<python>        a Python with the bpy module, for the Cycles reference (default python3)
#   REFERENCE=<png>            skip Cycles and use this reference picture
#   RENDER_DRIVER=vulkan       passed to --rendering-driver
#   SETTINGS="k=v ..."          extra project settings for every run, e.g. SETTINGS="rendering/pathtracing/max_diffuse_bounces=7"
#   LOOK=1                     AgX tone mapping and glow in both engines, for a picture to look at (not for the numbers)
# Needs: python3 with numpy and Pillow (and bpy for the reference), network access to polyhaven.com for the textures
# (once; they are kept in <work folder>/assets), and a window system (on a headless box use xvfb-run).
set -euo pipefail

if [ $# -lt 2 ]; then
	sed -n '2,16p' "$0"
	exit 2
fi
GODOT=$(realpath "$1")
WORK=$(mkdir -p "$2" && realpath "$2")
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../../.." && pwd)
MODES=${MODES:-"default preset"}
PYTHON_BPY=${PYTHON_BPY:-python3}
RENDER_DRIVER=${RENDER_DRIVER:-vulkan}

if [ ! -d "$WORK/assets" ]; then
	python3 -I "$HERE/fetch_assets.py" "$WORK"
fi

SUFFIX=""
LOOK_ARG=()
if [ -n "${LOOK:-}" ]; then
	SUFFIX="_look"
	LOOK_ARG=(--look)
fi
REF=${REFERENCE:-$WORK/reference$SUFFIX.png}
if [ ! -f "$REF" ]; then
	echo "== Cycles reference"
	"$PYTHON_BPY" "$HERE/blender_reference.py" --assets "$WORK/assets" --out "$REF" --samples "${SAMPLES:-256}" "${LOOK_ARG[@]}"
fi

RUNS=()
for MODE in $MODES; do
	PROJECT="$WORK/project_$MODE"
	OUT="$WORK/$MODE$SUFFIX.png"
	rm -f "$OUT" "${OUT%.png}.json"
	python3 -I "$HERE/make_project.py" --mode "$MODE" --dest "$PROJECT" --assets "$WORK/assets" --repo "$REPO" $(for s in ${SETTINGS:-}; do echo --set "$s"; done) > "$WORK/project_$MODE.txt"
	echo "== Godot run: $MODE"
	ARGS=(--path "$PROJECT" --rendering-driver "$RENDER_DRIVER" --resolution 960x540)
	if [ -n "${GPU_INDEX:-}" ]; then ARGS+=(--gpu-index "$GPU_INDEX"); fi
	if [ "$MODE" = pt ]; then MODE_FRAMES=${FRAMES:-600}; else MODE_FRAMES=${FRAMES:-150}; fi
	EXTRA=(--mode="$MODE" --out="$OUT" --frames="$MODE_FRAMES" "${LOOK_ARG[@]}")
	if [ -n "${FORCE_LEVEL:-}" ]; then EXTRA+=(--level="$FORCE_LEVEL"); fi
	# The project has to be imported once so that the scripts and scenes are found.
	"$GODOT" "${ARGS[@]}" --headless --import > "$WORK/import_$MODE.log" 2>&1 || true
	"$GODOT" "${ARGS[@]}" -- "${EXTRA[@]}" 2>&1 | tee "$WORK/run_$MODE.log" | grep -E "PHOTO-ROOM|ERROR" || true
	RUNS+=("$MODE=$OUT")
done

python3 -I "$HERE/compare.py" --ref "$REF" --out "$WORK/report$SUFFIX" "${RUNS[@]}"
echo "report: $WORK/report$SUFFIX/report.md  picture: $WORK/report$SUFFIX/sheet.png"
