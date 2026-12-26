#!/bin/bash
# Offline recording checks for Recorder Kit. Needs a Godot-Noa binary with the recorder module, Xvfb and a Vulkan driver
# (lavapipe is enough), python3 with numpy and PIL.
#   tests/run.sh <godot binary> [output dir]
set -u
GODOT=${1:?usage: run.sh <godot binary> [output dir]}
OUT=${2:-/tmp/recorder_kit_tests}
HERE=$(cd "$(dirname "$0")/.." && pwd)
export VK_ICD_FILENAMES=${VK_ICD_FILENAMES:-/usr/share/vulkan/icd.d/lvp_icd.json}
rm -rf "$OUT"; mkdir -p "$OUT"

run_case() { # name fps args...
	local name=$1 fps=$2; shift 2
	mkdir -p "$OUT/$name"
	xvfb-run -a -s "-screen 0 1280x720x24" "$GODOT" --path "$HERE" --rendering-driver vulkan --rendering-method mobile \
		--write-movie "$OUT/$name/shot.png" --fixed-fps "$fps" -- "$@" > "$OUT/$name/log.txt" 2>&1
	echo "case $name: exit $?"
}

run_case plain 30 --record-duration=1 --record-quit
run_case camera 30 --record-source=camera:MainCamera --record-size=1280x720 --record-duration=1 --record-quit
run_case samples 30 --record-samples=4 --record-duration=1 --record-quit
run_case settle 30 --record-settle=3 --record-duration=1 --record-quit
run_case node 30 --record-source=node:Cube --record-size=320x180 --record-duration=0.5 --record-quit
run_case range 30 --record-start=0.5 --record-duration=0.5 --record-quit
python3 -I "$HERE/tests/check.py" "$OUT"
