#!/usr/bin/env bash
# UniversalAdditionalCameraData.cameraStack driven from C#: add, remove, clear at run time, a stack that survives a scene change,
# an overlay destroyed while it is in the stack. Needs the camera_stack module in the mono editor build.
# Usage: run.sh /path/to/godot.mono  (needs NUGET_CONFIG with the local GodotSharp packages)
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
GODOT="${1:?path to the mono editor binary}"
OUT="${OUT:-/tmp/unity_camera_stack_cs}"
rm -rf "$OUT"; mkdir -p "$OUT"
cp "$HERE"/Main.cs "$HERE"/main.tscn "$HERE"/project.godot "$OUT"/
sed 's#\.\./\.\./\.\./\.\./unity_compat#'"$HERE"'/../../../../unity_compat#' "$HERE/UnityCameraStackTest.csproj" > "$OUT/UnityCameraStackTest.csproj"
[ -n "${NUGET_CONFIG:-}" ] && cp "$NUGET_CONFIG" "$OUT/nuget.config"
cd "$OUT"
dotnet build UnityCameraStackTest.csproj --nologo -v q 2>&1 | tail -5
"$GODOT" --headless --path "$OUT" --import >/dev/null 2>&1 || true
set +e
timeout 120 "$GODOT" --headless --path "$OUT" > run.log 2>&1
code=$?
set -e
grep -E "^(PASS|FAIL|DONE)" run.log || true
if grep -q "ObjectDisposedException" run.log; then echo "FAIL ObjectDisposedException in the log"; grep -m3 -B1 -A6 ObjectDisposedException run.log; code=1; fi
if grep -qE "Leaked unsafe reference|rc_owner" run.log; then echo "FAIL leaked Godot objects at shutdown"; grep -m3 -E "Leaked unsafe reference|rc_owner" run.log; code=1; fi
if grep -qE "^(ERROR|SCRIPT ERROR|USER ERROR)" run.log; then echo "FAIL engine errors in the log"; grep -m5 -E "^(ERROR|SCRIPT ERROR|USER ERROR)" run.log; code=1; fi
if [ $code -ne 0 ] || grep -q "^FAIL" run.log || ! grep -q "^DONE" run.log; then echo "unity_camera_stack_cs: FAILED (exit $code)"; tail -30 run.log; exit 1; fi
echo "unity_camera_stack_cs: ALL OK"
