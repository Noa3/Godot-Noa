#!/bin/bash
# Offline recording checks for Recorder Kit. Needs a Godot-Noa binary with the recorder module, Xvfb and a Vulkan driver
# (lavapipe is enough), python3 with numpy and PIL.
#   tests/run.sh <godot binary> [output dir]
# Environment: RK_REAL_DISPLAY=1 uses the current display instead of Xvfb (real GPU), RK_METHOD=forward_plus|mobile|gl_compatibility
# (default mobile), VK_ICD_FILENAMES (default: lavapipe; set it to your own driver or to "" for the system default).
set -u
GODOT=${1:?usage: run.sh <godot binary> [output dir]}
OUT=${2:-/tmp/recorder_kit_tests}
HERE=$(cd "$(dirname "$0")/.." && pwd)
if [ -z "${RK_REAL_DISPLAY:-}" ]; then export VK_ICD_FILENAMES=${VK_ICD_FILENAMES-/usr/share/vulkan/icd.d/lvp_icd.json}; fi
METHOD=${RK_METHOD:-mobile}
RUNNER=(xvfb-run -a -s "-screen 0 1280x720x24")
[ -n "${RK_REAL_DISPLAY:-}" ] && RUNNER=()
rm -rf "$OUT"; mkdir -p "$OUT"
# Fills .godot (class names of the scripts); a fresh checkout has none.
"$GODOT" --headless --path "$HERE" --import --quit > /dev/null 2>&1 || true

run_case() { # name fps extension args...
	local name=$1 fps=$2 ext=$3; shift 3
	mkdir -p "$OUT/$name"
	timeout 600 "${RUNNER[@]}" "$GODOT" --path "$HERE" --rendering-driver vulkan --rendering-method "$METHOD" \
		--write-movie "$OUT/$name/shot.$ext" --fixed-fps "$fps" -- "$@" > "$OUT/$name/log.txt" 2>&1
	echo "case $name: exit $?"
}

run_case plain 30 png --record-duration=1 --record-quit
run_case camera 30 png --record-source=camera:MainCamera --record-size=1280x720 --record-duration=1 --record-quit
run_case samples 30 png --record-samples=4 --record-duration=1 --record-quit
run_case settle 30 png --record-settle=3 --record-duration=1 --record-quit
run_case node 30 png --record-source=node:Cube --record-size=320x180 --record-duration=0.5 --record-quit
run_case range 30 png --record-start=0.5 --record-duration=0.5 --record-quit
# Other writers: 20 frames of 160x90 at 20 fps (1 s).
run_case jpg 20 jpg --record-size=160x90 --record-source=camera:MainCamera --record-duration=1 --record-quit
run_case apng 20 apng --record-size=160x90 --record-source=camera:MainCamera --record-duration=1 --record-quit
run_case gif 20 gif --record-size=160x90 --record-source=camera:MainCamera --record-duration=1 --record-quit
run_case webp 20 webp --record-size=160x90 --record-source=camera:MainCamera --record-duration=1 --record-quit
if command -v ffmpeg > /dev/null; then
	run_case webm 20 webm --record-size=320x180 --record-source=camera:MainCamera --record-duration=1 --record-quit
	run_case mp4 20 mp4 --record-size=321x181 --record-source=camera:MainCamera --record-duration=1 --record-quit
	run_case mkv 20 mkv --record-size=320x180 --record-source=camera:MainCamera --record-duration=1 --record-quit
fi
# Live recording (real time, real audio path): 2 s each.
live_case() { # name extension args...
	local name=$1 ext=$2; shift 2
	mkdir -p "$OUT/$name"
	timeout 600 "${RUNNER[@]}" "$GODOT" --path "$HERE" --rendering-driver vulkan --rendering-method "$METHOD" res://tests/live_scene.tscn \
		-- --live-out="$OUT/$name/rec.$ext" --live-seconds=2 --live-size=320x180 "$@" > "$OUT/$name/log.txt" 2>&1
	echo "case $name: exit $?"
}
live_case live_webp webp --live-fps=15
live_case live_gif gif --live-fps=15
if command -v ffmpeg > /dev/null; then
	live_case live_mp4 mp4 --live-fps=30 --live-audio
fi
# The plan and stills helpers of the Recorder window (no display needed).
"$GODOT" --headless --path "$HERE" -s tests/plan_test.gd > "$OUT/plan_test.log" 2>&1 || { cat "$OUT/plan_test.log"; echo "plan_test FAILED"; exit 1; }
grep -c '^PASS' "$OUT/plan_test.log" | sed 's/^/plan_test passes: /'
python3 -I "$HERE/tests/check.py" "$OUT"
