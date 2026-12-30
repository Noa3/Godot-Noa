#!/usr/bin/env bash
# Compiling the scripts of an imported Unity project asks first in the editor; these headless tests allow it.
export GODOTN_UNITY_BUILD=1
# Builds this project against a mono editor build (module_mono_enabled, module_ui_toolkit_enabled, module_unity_api_enabled) and
# runs it headless. Prints "ALL OK" when every check passed. Usage: run.sh /path/to/godot.mono  (NUGET_CONFIG=... lists the local GodotSharp packages)
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
GODOT="${1:?path to the mono editor binary}"
OUT="${OUT:-/tmp/unity_uielements_cs}"
rm -rf "$OUT"; mkdir -p "$OUT"
cp "$HERE"/Main.cs "$HERE"/main.tscn "$HERE"/main.uxml "$HERE"/project.godot "$OUT"/
sed 's#\.\./\.\./\.\./\.\./unity_compat#'"$HERE"'/../../../../unity_compat#' "$HERE/UnityUiElementsTest.csproj" > "$OUT/UnityUiElementsTest.csproj"
[ -n "${NUGET_CONFIG:-}" ] && cp "$NUGET_CONFIG" "$OUT/nuget.config"
cd "$OUT"
dotnet build UnityUiElementsTest.csproj --nologo -v q 2>&1 | tail -5
"$GODOT" --headless --path "$OUT" --import >/dev/null 2>&1 || true
LOG=$(timeout 120 "$GODOT" --headless --path "$OUT" 2>&1 | grep -E "^(PASS|FAIL|DONE)" || true)
echo "$LOG"
if echo "$LOG" | grep -q "^FAIL" || ! echo "$LOG" | tail -1 | grep -q "^DONE"; then echo "unity_uielements_cs: FAILED"; exit 1; fi
echo "unity_uielements_cs: ALL OK"
