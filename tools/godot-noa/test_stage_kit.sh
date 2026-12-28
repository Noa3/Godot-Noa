#!/usr/bin/env bash
# Runs the three Stage Kit demos for a few frames each and checks that they start, print no script or
# shader errors and draw a picture that is not empty. Pictures go to the output folder.
#
#   tools/godot-noa/test_stage_kit.sh <godot binary> [output folder] [extra godot arguments]
#
# Needs a display and a GPU driver, or xvfb-run and Mesa's software Vulkan (lavapipe):
#   VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json tools/godot-noa/test_stage_kit.sh <binary>
# Each demo gets STAGE_KIT_TIMEOUT seconds (default 120); a demo that does not finish, for example a process that hangs at exit,
# is reported as its own failure ("HANG") and killed.
# Extra arguments, for example the Compatibility renderer:
#   tools/godot-noa/test_stage_kit.sh <binary> /tmp/stage --rendering-method gl_compatibility --rendering-driver opengl3
set -u
BIN=${1:?usage: test_stage_kit.sh <godot binary> [output folder] [extra godot arguments]}
OUT=${2:-/tmp/stage_kit_shots}
shift $(( $# > 2 ? 2 : $# ))
HERE=$(cd "$(dirname "$0")/../.." && pwd)
PROJECT="$HERE/misc/noa/packages/stage_kit"
mkdir -p "$OUT" "$PROJECT/.godot"
# The editor writes this list when it scans a project; a project that was never opened has none,
# and then the global class Stage would not be found.
cat > "$PROJECT/.godot/global_script_class_cache.cfg" <<'CACHE'
list=Array[Dictionary]([{
"base": &"RefCounted",
"class": &"Stage",
"icon": "",
"is_abstract": false,
"is_tool": false,
"language": &"GDScript",
"path": "res://addons/stage_kit/stage.gd"
}])
CACHE
RUN=()
if [ -z "${DISPLAY:-}" ]; then RUN=(xvfb-run -a -s "-screen 0 1280x720x24"); fi
TIMEOUT=${STAGE_KIT_TIMEOUT:-120}
fail=0
for demo in product_shot galaxy island; do
	rm -f "$OUT/$demo"*.png
	log="$OUT/$demo.log"
	"${RUN[@]}" timeout -k 10 "$TIMEOUT" "$BIN" --path "$PROJECT" --script "res://addons/stage_kit/demo/$demo.gd" \
		--write-movie "$OUT/$demo.png" --fixed-fps 30 --quit-after 6 "$@" > "$log" 2>&1
	code=$?
	if [ "$code" -eq 124 ] || [ "$code" -eq 137 ]; then
		echo "HANG $demo: did not finish within ${TIMEOUT} s (killed); last lines of the log:"; tail -n 3 "$log"; fail=1; continue
	fi
	last=$(ls "$OUT/$demo"*.png 2>/dev/null | tail -n 1)
	if [ "$code" -ne 0 ] || [ -z "$last" ]; then
		echo "FAIL $demo: exit code $code, picture: ${last:-none}"; fail=1; continue
	fi
	if grep -E "SCRIPT ERROR|SHADER ERROR|Parse Error|Invalid call|Node not inside tree" "$log" > "$OUT/$demo.errors"; then
		echo "FAIL $demo: errors in the log:"; head -n 5 "$OUT/$demo.errors"; fail=1; continue
	fi
	python3 - "$last" <<'PY' || { echo "FAIL $demo: picture is nearly one colour"; fail=1; continue; }
import sys
from PIL import Image, ImageStat
image = Image.open(sys.argv[1]).convert("L")
sys.exit(0 if ImageStat.Stat(image).stddev[0] > 8.0 else 1)
PY
	echo "ok $demo ($last)"
done
[ "$fail" -eq 0 ] && echo "RESULT: PASS" || echo "RESULT: FAIL"
exit "$fail"
