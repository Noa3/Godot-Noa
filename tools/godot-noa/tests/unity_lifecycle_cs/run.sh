#!/usr/bin/env bash
# Compiling the scripts of an imported Unity project asks first in the editor; these headless tests allow it.
export GODOTN_UNITY_BUILD=1
# Scripts that reparent, destroy, clone and throw in Awake/OnEnable while a scene is built must not take the engine down.
# Usage: run.sh /path/to/godot.mono  (needs NUGET_CONFIG with the local GodotSharp packages)
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
GODOT="${1:?path to the mono editor binary}"
OUT="${OUT:-/tmp/unity_lifecycle_cs}"
rm -rf "$OUT"; mkdir -p "$OUT"
cp "$HERE"/Main.cs "$HERE"/Scripts.cs "$HERE"/ApiCompile.cs "$HERE"/main.tscn "$HERE"/project.godot "$OUT"/
sed 's#\.\./\.\./\.\./\.\./unity_compat#'"$HERE"'/../../../../unity_compat#' "$HERE/UnityLifecycleTest.csproj" > "$OUT/UnityLifecycleTest.csproj"
[ -n "${NUGET_CONFIG:-}" ] && cp "$NUGET_CONFIG" "$OUT/nuget.config"
cd "$OUT"
dotnet build UnityLifecycleTest.csproj --nologo -v q 2>&1 | tail -5
"$GODOT" --headless --path "$OUT" --import >/dev/null 2>&1 || true
set +e
timeout 120 "$GODOT" --headless --path "$OUT" > run.log 2>&1
code=$?
set -e
grep -E "^(PASS|FAIL|DONE)" run.log || true
if grep -q "ObjectDisposedException" run.log; then echo "FAIL ObjectDisposedException in the log"; grep -m3 -B1 -A6 ObjectDisposedException run.log; code=1; fi
if grep -qE "Leaked unsafe reference|rc_owner" run.log; then echo "FAIL leaked Godot objects at shutdown"; grep -m3 -E "Leaked unsafe reference|rc_owner" run.log; code=1; fi
if [ $code -ne 0 ] || grep -q "^FAIL" run.log || ! grep -q "^DONE" run.log; then echo "unity_lifecycle_cs: FAILED (exit $code)"; tail -30 run.log; exit 1; fi
echo "unity_lifecycle_cs: ALL OK"
