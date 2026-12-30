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

# The editor's user data lives in an own folder so that "no crash report was written" is checkable.
export XDG_DATA_HOME="$OUT/xdg"
USERDIR="$XDG_DATA_HOME/godot/app_userdata/UnityLifecycleTest"
FAILED=0
fail() { echo "FAIL $*"; FAILED=1; }

# run_case <name> <headless|windowed> <quit: tree|app|close> [VAR=value ...]
# A windowed case runs under xvfb-run with software Vulkan (lavapipe); set LIFECYCLE_DRIVER=opengl3 to use llvmpipe GL instead.
# Every case must exit with code 0 and must not leave a crash report (the shutdown crash of a mismatching GodotSharp wrote one).
run_case() {
	local name="$1" mode="$2" quit="$3"; shift 3
	local log="run_$name.log" cmd=("$GODOT" --path "$OUT")
	rm -rf "$XDG_DATA_HOME"
	if [ "$mode" = headless ]; then cmd+=(--headless); else cmd=(xvfb-run -a -s "-screen 0 1280x720x24" "${cmd[@]}" --rendering-driver "${LIFECYCLE_DRIVER:-vulkan}"); fi
	set +e
	env LIFECYCLE_QUIT="$quit" "$@" timeout 180 "${cmd[@]}" > "$log" 2>&1
	local code=$?
	set -e
	grep -E "^(PASS|FAIL|DONE)" "$log" | grep -v "^PASS" || true
	if [ $code -ne 0 ]; then fail "$name: exit code $code (expected 0)"; tail -15 "$log"; fi
	if ! grep -q "^DONE" "$log"; then fail "$name: the test did not finish (no DONE)"; fi
	if grep -q "^FAIL" "$log"; then fail "$name: a check failed"; fi
	if ls "$USERDIR"/crash_reports/* >/dev/null 2>&1; then fail "$name: a crash report was written"; ls "$USERDIR"/crash_reports; head -12 "$USERDIR"/crash_reports/* 2>/dev/null; fi
	if grep -q "ObjectDisposedException" "$log"; then fail "$name: ObjectDisposedException in the log"; grep -m3 -B1 -A6 ObjectDisposedException "$log"; fi
	if grep -qE "Leaked unsafe reference|rc_owner" "$log"; then fail "$name: leaked Godot objects at shutdown"; grep -m3 -E "Leaked unsafe reference|rc_owner" "$log"; fi
	echo "case $name ($mode, quit=$quit): exit $code"
}

run_case headless headless tree
# The wrapper of the InputManager singleton cannot be created: its binding has no owner when C# is finalized. The engine must warn and exit 0.
run_case missing-wrapper-headless headless tree LIFECYCLE_MISSING_WRAPPER=InputManager,Timer
grep -q "C# wrapper for 'InputManager' was never created" run_missing-wrapper-headless.log || fail "missing-wrapper-headless: the warning naming InputManager is missing"

if command -v xvfb-run >/dev/null 2>&1 && [ "${LIFECYCLE_NO_WINDOWED:-0}" != 1 ]; then
	run_case windowed-tree windowed tree
	run_case windowed-app windowed app
	run_case windowed-close windowed close
	run_case missing-wrapper-windowed windowed app LIFECYCLE_MISSING_WRAPPER=InputManager,Timer
	grep -q "C# wrapper for 'InputManager' was never created" run_missing-wrapper-windowed.log || fail "missing-wrapper-windowed: the warning naming InputManager is missing"
else
	echo "SKIP windowed cases: xvfb-run is not installed (apt install xvfb) or LIFECYCLE_NO_WINDOWED=1"
fi

if [ $FAILED -ne 0 ]; then echo "unity_lifecycle_cs: FAILED"; exit 1; fi
echo "unity_lifecycle_cs: ALL OK"
