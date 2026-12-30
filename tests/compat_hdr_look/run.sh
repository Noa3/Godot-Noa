#!/usr/bin/env bash
# Usage: tests/compat_hdr_look/run.sh <godot binary>
# Runs the test in the Compatibility renderer twice: without and with rendering/gl_compatibility/hdr_look.
# Needs a display or xvfb-run; with software GL set LIBGL_ALWAYS_SOFTWARE=1.
set -u
BIN=${1:?usage: run.sh <godot binary>}
DIR=$(cd "$(dirname "$0")" && pwd)
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
fail=0
for mode in old hdr; do
	rm -rf "$TMP/p"; cp -r "$DIR" "$TMP/p"
	if [ "$mode" = hdr ]; then
		printf 'gl_compatibility/hdr_look=true\n' >> "$TMP/p/project.godot"
	fi
	echo "== hdr_look $([ $mode = hdr ] && echo on || echo off)"
	out=$(xvfb-run -a "$BIN" --path "$TMP/p" --rendering-method gl_compatibility --rendering-driver opengl3 --fixed-fps 30 -- $mode 2>&1)
	echo "$out" | grep -E "METRIC|RESULT|SCRIPT ERROR|shader compilation"
	echo "$out" | grep -q "RESULT: PASS" || fail=1
done
[ $fail = 0 ] && echo "ALL PASS" || echo "SOME FAILED"
exit $fail
