#!/usr/bin/env bash
# Tests --check-project: a project with known errors must report them with file and line (text and JSON), a clean
# project must pass, a project that was never opened must get its class list refreshed.
#   tests/check_project/run.sh <godot binary>
set -u
BIN=${1:?usage: run.sh <godot binary>}
HERE=$(cd "$(dirname "$0")" && pwd)
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
RUN=()
if [ -z "${DISPLAY:-}" ]; then RUN=(xvfb-run -a); fi
cp -r "$HERE/fixture" "$TMP/bad"
( cd "$TMP/bad" && for f in $(find . -name '*.txt'); do mv "$f" "${f%.txt}"; done )
fail=0
if python3 "$HERE/../../tools/godot-noa/gen_check_project_header.py" --check; then echo "PASS header matches tools/godot-noa/check_project.gd"; else echo "FAIL main/check_project_script.h is out of date: run tools/godot-noa/gen_check_project_header.py"; fail=1; fi
expect() { if grep -q -- "$2" "$TMP/$1.out"; then echo "PASS $1: $2"; else echo "FAIL $1: missing '$2'"; fail=1; fi; }

"${RUN[@]}" "$BIN" --path "$TMP/bad" --check-project --check-no-csharp > "$TMP/text.out" 2>&1; code=$?
[ $code = 1 ] && echo "PASS text: exit code 1" || { echo "FAIL text: exit code $code"; fail=1; }
expect text "res://a.gd:5: error"
expect text "hint: The value has no known type"
expect text "res://s.gdshader:2: error"
expect text "res://project.godot: error: application/run/main_scene"
expect text "res://project.godot: error: autoload 'Gone'"
expect text "res://sc.tscn: error"

"${RUN[@]}" "$BIN" --path "$TMP/bad" --check-project --check-json --check-no-csharp > "$TMP/json.raw" 2>&1
grep '^{' "$TMP/json.raw" | tail -1 > "$TMP/json.out"
python3 - "$TMP/json.out" <<'PY' || fail=1
import json, sys
d = json.loads(open(sys.argv[1]).read())
assert d["ok"] is False
assert any(e["file"] == "res://a.gd" and e["line"] == 5 for e in d["errors"]), "a.gd:5"
assert any(e.get("cascade") for e in d["errors"]), "a cascade error is marked"
assert d["checked"]["scripts"] == 2 and d["checked"]["shaders"] == 2, d["checked"]
print("PASS json: structure")
PY

"${RUN[@]}" "$BIN" --headless --path "$TMP/bad" --check-project --check-no-csharp > "$TMP/headless.out" 2>&1
expect headless "skipped: shaders: no renderer"

# a clean project
mkdir -p "$TMP/good" && cat > "$TMP/good/project.godot" <<'P'
config_version=5
[application]
config/name="good"
P
printf 'extends Node\nclass_name GoodOne\nfunc f() -> int:\n\treturn 1\n' > "$TMP/good/a.gd"
printf 'extends Node\nfunc g() -> int:\n\treturn GoodOne.new().f()\n' > "$TMP/good/b.gd"
"${RUN[@]}" "$BIN" --path "$TMP/good" --check-project > "$TMP/good.out" 2>&1; code=$?
[ $code = 0 ] && echo "PASS good: exit code 0" || { echo "FAIL good: exit code $code"; tail -5 "$TMP/good.out"; fail=1; }
expect good "0 errors"

# C#: only when dotnet is installed
if command -v dotnet > /dev/null; then
	mkdir -p "$TMP/cs" && cp "$TMP/bad/csharp/"* "$TMP/cs/" && cp "$TMP/good/project.godot" "$TMP/cs/"
	"${RUN[@]}" "$BIN" --path "$TMP/cs" --check-project > "$TMP/cs.out" 2>&1
	expect cs "Broken.cs:1: error: CS0029"
else
	echo "SKIP csharp: dotnet not installed"
fi
exit $fail
