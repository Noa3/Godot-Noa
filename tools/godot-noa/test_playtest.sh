#!/usr/bin/env bash
# Checks the play test helper of the test_framework package: a passing script, a failing check, an engine error,
# the hang watchdog, baselines (written, equal, different) and the headless run.
#
#   tools/godot-noa/test_playtest.sh <godot binary> [output folder]
#
# Needs a display and a GPU driver, or xvfb-run and Mesa's software Vulkan (lavapipe), like test_stage_kit.sh.
set -u
BIN=${1:?usage: test_playtest.sh <godot binary> [output folder]}
OUT=${2:-/tmp/playtest_check}
HERE=$(cd "$(dirname "$0")/../.." && pwd)
PROJECT="$HERE/misc/noa/packages/test_framework"
mkdir -p "$OUT" "$PROJECT/.godot"
RUN=()
if [ -z "${DISPLAY:-}" ]; then RUN=(xvfb-run -a -s "-screen 0 1280x720x24"); fi
CLI=res://addons/test_framework/playtest_cli.gd
SCENE=res://tests/play/demo_scene.tscn
fail=0

# run <name> <expected exit code> <expected text or -> <godot args before -s...> -- <cli args>
run() {
	local name=$1 want=$2 text=$3; shift 3
	rm -rf "$OUT/$name"; mkdir -p "$OUT/$name"
	"${RUN[@]}" timeout -k 5 90 "$BIN" --path "$PROJECT" "$@" > "$OUT/$name.log" 2>&1
	local code=$?
	local ok=1
	[ "$code" = "$want" ] || ok=0
	if [ "$text" != "-" ] && ! grep -q -- "$text" "$OUT/$name.log"; then ok=0; fi
	if [ $ok = 1 ]; then echo "PASS $name (exit $code)"; else echo "FAIL $name: exit $code, wanted $want and text '$text' (see $OUT/$name.log)"; fail=1; fi
}

run pass 0 "0 failures" -s $CLI -- --scene=$SCENE --play=res://tests/play/play_demo.gd --out="$OUT/pass"
run fail 1 "this check is meant to fail" -s $CLI -- --scene=$SCENE --play=res://tests/play/play_fail.gd --out="$OUT/fail"
run error 1 "deliberate error" -s $CLI -- --scene=$SCENE --play=res://tests/play/play_error.gd --out="$OUT/error"
run missing 2 "could not load" -s $CLI -- --play=res://tests/play/does_not_exist.gd
# The watchdog kills the process: the shell sees the signal (137).
run hang 137 "PLAYTEST HANG" -s $CLI -- --scene=$SCENE --play=res://tests/play/play_hang.gd --stall=2 --out="$OUT/hang"
run headless 0 "0 failures" --headless -s $CLI -- --scene=$SCENE --play=res://tests/play/play_demo.gd --out="$OUT/headless"

# Baselines: write one, compare equal, then compare after the cube moved.
rm -rf "$OUT/base"; mkdir -p "$OUT/base"
run base_write 0 "wrote baseline" -s $CLI -- --scene=$SCENE --play=res://tests/play/play_baseline.gd --out="$OUT/base" --update-baselines
run base_same 0 "0 failures" -s $CLI -- --scene=$SCENE --play=res://tests/play/play_baseline.gd --out="$OUT/base"
PLAYTEST_MOVE=1 run base_diff 1 "differs from" -s $CLI -- --scene=$SCENE --play=res://tests/play/play_baseline.gd --out="$OUT/base"

exit $fail
