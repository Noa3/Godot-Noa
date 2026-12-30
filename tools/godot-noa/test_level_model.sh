#!/usr/bin/env bash
# Tests the scripted modelling of the Level Kit: the package's own checks (tests/run.gd), then level_model_cli.gd on a
# good model (exit 0, JSON), on a model with a hole (exit 1, the hole is named), on bad input (exit 2), and the four
# pictures plus the sheet (needs a display and a GPU driver, or xvfb-run and Mesa's software Vulkan like the other
# package tests; skipped with --headless style runs by passing NO_PICTURES=1).
#
#   tools/godot-noa/test_level_model.sh <godot binary>
set -u
BIN=${1:?usage: test_level_model.sh <godot binary>}
HERE=$(cd "$(dirname "$0")/../.." && pwd)
PROJECT="$HERE/misc/noa/packages/level_kit"
CLI=res://addons/level_kit/level_model_cli.gd
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
fail=0
ok() { echo "PASS $1"; }
bad() { echo "FAIL $1"; fail=1; }
RUN=()
if [ -z "${DISPLAY:-}" ]; then RUN=(xvfb-run -a -s "-screen 0 1280x720x24"); fi

# A project nobody opened has no class list; the project check writes it (and checks that every script compiles).
"$BIN" --headless --path "$PROJECT" --check-project --check-no-csharp --check-no-shaders > "$TMP/check.out" 2>&1

"$BIN" --headless --path "$PROJECT" -s tests/run.gd > "$TMP/unit.out" 2>&1
if grep -q "^RESULT: PASS" "$TMP/unit.out"; then ok "package checks (tests/run.gd)"; else bad "package checks"; grep "FAIL" "$TMP/unit.out" | head; fi

cli() { # outfile args...
	local out=$1; shift
	"$BIN" --headless --path "$PROJECT" -s "$CLI" -- "$@" > "$out" 2>&1
	return $?
}
cli "$TMP/good.out" --model=res://addons/level_kit/demo/model_example.gd --json --no-picture; code=$?
[ $code = 0 ] && ok "good model: exit code 0" || { bad "good model: exit code $code"; head -5 "$TMP/good.out"; }
python3 - "$TMP/good.out" <<'PY' || fail=1
import json, sys
line = [l for l in open(sys.argv[1]).read().splitlines() if l.startswith("{")][-1]
d = json.loads(line)
assert d["ok"] is True and d["watertight"] is True and d["shells"] == 5, d
assert d["unused_vertices"] == 0 and d["issues"] == [], d
print("PASS good model: JSON report (5 shells, watertight, no issues)")
PY

cli "$TMP/bad.out" --model=res://addons/level_kit/demo/model_broken.gd --json --faces --no-picture; code=$?
[ $code = 1 ] && ok "broken model: exit code 1" || bad "broken model: exit code $code"
python3 - "$TMP/bad.out" <<'PY' || fail=1
import json, sys
text = open(sys.argv[1]).read().splitlines()
d = json.loads([l for l in text if l.startswith("{")][-1])
assert d["ok"] is False and d["open_edges"] == 4 and d["watertight"] is False, d
assert any("open edges" in i for i in d["issues"]), d["issues"]
assert sum(1 for l in text if l.startswith("face ")) == 5, "--faces lists the 5 faces left"
print("PASS broken model: 4 open edges named, faces listed")
PY

cli "$TMP/none.out"; code=$?
[ $code = 2 ] && ok "no --model: exit code 2" || bad "no --model: exit code $code"
cli "$TMP/missing.out" --model=res://nothing.gd; code=$?
[ $code = 2 ] && ok "missing script: exit code 2" || bad "missing script: exit code $code"

if [ -z "${NO_PICTURES:-}" ]; then
	"${RUN[@]}" "$BIN" --path "$PROJECT" -s "$CLI" -- --model=res://addons/level_kit/demo/model_example.gd --out="$TMP/pics" > "$TMP/pics.out" 2>&1; code=$?
	if [ $code = 0 ] && [ -f "$TMP/pics/sheet.png" ] && [ "$(stat -c %s "$TMP/pics/sheet.png")" -gt 15000 ]; then ok "pictures: sheet.png is not empty"; else bad "pictures (exit $code)"; tail -5 "$TMP/pics.out"; fi
	for v in front right top iso; do [ -f "$TMP/pics/$v.png" ] || { bad "pictures: $v.png missing"; }; done
fi
[ $fail = 0 ] && echo "RESULT: PASS" || echo "RESULT: FAIL"
exit $fail
