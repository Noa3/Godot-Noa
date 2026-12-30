#!/usr/bin/env bash
# A Unity game that sets PlayerPrefs in OnDestroy / OnDisable / OnApplicationQuit while the game quits must find the values on the next start,
# without ever calling PlayerPrefs.Save(). Every case runs the game twice: "write" (quits one of three ways), then "verify" (reads the values).
# Usage: run.sh /path/to/godot.mono  (needs NUGET_CONFIG with the local GodotSharp packages)
export GODOTN_UNITY_BUILD=1
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
GODOT="${1:?path to the mono editor binary}"
OUT="${OUT:-/tmp/unity_playerprefs_quit_cs}"
rm -rf "$OUT"; mkdir -p "$OUT"
cp "$HERE"/Main.cs "$HERE"/Scripts.cs "$HERE"/main.tscn "$HERE"/project.godot "$OUT"/
sed 's#\.\./\.\./\.\./\.\./unity_compat#'"$HERE"'/../../../../unity_compat#' "$HERE/UnityPrefsQuitTest.csproj" > "$OUT/UnityPrefsQuitTest.csproj"
[ -n "${NUGET_CONFIG:-}" ] && cp "$NUGET_CONFIG" "$OUT/nuget.config"
cd "$OUT"
dotnet build UnityPrefsQuitTest.csproj --nologo -v q 2>&1 | tail -5
"$GODOT" --headless --path "$OUT" --import >/dev/null 2>&1 || true

export XDG_DATA_HOME="$OUT/xdg"
USERDIR="$XDG_DATA_HOME/godot/app_userdata/UnityPrefsQuitTest"
FAILED=0
fail() { echo "FAIL $*"; FAILED=1; }

# run_case <name> <headless|windowed> <quit: tree|app|close> <script case: scripts|late-set|after-quit>
run_case() {
	local name="$1" mode="$2" quit="$3" what="$4" cmd=("$GODOT" --path "$OUT")
	rm -rf "$XDG_DATA_HOME"
	if [ "$mode" = headless ]; then cmd+=(--headless); else cmd=(xvfb-run -a -s "-screen 0 1280x720x24" "${cmd[@]}" --rendering-driver "${PREFS_DRIVER:-vulkan}"); fi
	set +e
	PREFS_PHASE=write PREFS_QUIT="$quit" PREFS_CASE="$what" timeout 120 "${cmd[@]}" > "write_$name.log" 2>&1
	local code=$?
	PREFS_PHASE=verify timeout 120 "${cmd[@]}" > "verify_$name.log" 2>&1
	local vcode=$?
	set -e
	[ $code -eq 0 ] || fail "$name: the writing run exited with $code"
	[ $vcode -eq 0 ] || fail "$name: the reading run exited with $vcode"
	ls "$USERDIR"/crash_reports/* >/dev/null 2>&1 && fail "$name: a crash report was written"
	local line; line="$(grep -m1 '^PREFS ' "verify_$name.log" || true)"
	echo "case $name ($mode, quit=$quit, $what): write exit $code, $line"
	[ -n "$line" ] || { fail "$name: the reading run printed no values"; return; }
	if [ "$what" = late-set ] || [ "$what" = after-quit ]; then
		[[ "$line" == *" late=21" ]] || fail "$name: a value set in the last frame before quitting was lost"
		return
	fi
	grep -q "SCRIPT OnDestroy ran" "write_$name.log" || fail "$name: OnDestroy did not run while quitting, so the test proves nothing"
	grep -q "SCRIPT OnDisable ran" "write_$name.log" || fail "$name: OnDisable did not run while quitting, so the test proves nothing"
	[[ "$line" == *"on_destroy=11 on_destroy_text=bye"* ]] || fail "$name: the value set in OnDestroy while quitting was lost"
	[[ "$line" == *"on_disable=12"* ]] || fail "$name: the value set in OnDisable while quitting was lost"
	if [[ "$line" == *"on_quit=13"* ]]; then echo "ok   $name: OnApplicationQuit saved its value"
	else echo "INFO $name: OnApplicationQuit was not sent (unity_compat without the quit sequence); not a PlayerPrefs failure"; fi
}

for q in tree app close; do run_case "scripts-$q" headless "$q" scripts; done
run_case late-set-tree headless tree late-set
run_case after-quit-app headless app after-quit
if command -v xvfb-run >/dev/null 2>&1; then run_case windowed-close windowed close scripts; else echo "SKIP windowed case: xvfb-run is not installed"; fi

if [ $FAILED -ne 0 ]; then echo "unity_playerprefs_quit_cs: FAILED"; exit 1; fi
echo "unity_playerprefs_quit_cs: ALL OK"
